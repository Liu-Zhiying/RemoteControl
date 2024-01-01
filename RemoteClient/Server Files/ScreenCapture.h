#ifndef __SCREEN_CAPTURE_H
#define __SCREEN_CAPTURE_H

#include <d3d9.h>
#include <Windows.h>
#include <d3dx9tex.h>
#include "Protocols.h"

class ScreenCapture
{
	IDirect3D9* pDirectXObj;
	IDirect3DDevice9* pDevice;
	IDirect3DSurface9* pSurface;
	ScreenCapture() : pDirectXObj(NULL), pDevice(NULL), pSurface(NULL) {}
	bool DrawCursor(UINT* corsorX, UINT* cursorY);
public:
	static ScreenCapture& getInstance() 
	{ 
		static ScreenCapture capturer;
		return capturer;
	}
	using AllocMemCallback = LPBYTE(*)(bytelen_t byteLen, void* param);
	bool init();
	bool isInited();
	bool captureAndSaveToFileW(LPCWSTR pwszFileName, D3DXIMAGE_FILEFORMAT format);
	bool capture(D3DSURFACE_DESC* desc, bytelen_t* pByteLen, LPBYTE* pResult, UINT* cursorX, UINT* cursorY, AllocMemCallback allocator, void* param);
	void deinit();
	~ScreenCapture();
};

//½ØÍ¼Í¼ÏñÊý¾Ý°ïÖúÀà
class ScreenImageTransHelper
{
public:
	static bool fillMessageWithImage(Message& msg, ScreenCapture& capturer);
	static bool getFrontInfoInMessage(Message& msg, int32_t* pWidth, int32_t* pHeight,
		int32_t* pX, int32_t* pY);
	static void* getImageRawDataInMessage(Message& msg, bytelen_t* pByteLen);
private:
	static uint8_t* messageAllocCallback(bytelen_t byteLen, void* param);
};

#endif
