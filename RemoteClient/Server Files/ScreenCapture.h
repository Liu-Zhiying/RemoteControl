#ifndef __SCREEN_CAPTURE_H
#define __SCREEN_CAPTURE_H

#include <d3d9.h>
#include <Windows.h>
#include <d3dx9tex.h>

class ScreenCapture
{
	IDirect3D9* pDirectXObj;
	IDirect3DDevice9* pDevice;
	IDirect3DSurface9* pSurface;
	static ScreenCapture capturer;
	ScreenCapture() : pDirectXObj(NULL), pDevice(NULL), pSurface(NULL) {}
	bool DrawCursor(UINT* corsorX, UINT* cursorY);
public:
	static ScreenCapture& GetInstance() { return capturer; }
	using AllocMemCallback = LPBYTE(*)(size_t byteLen, void* param);
	bool init();
	bool isInited();
	bool CaptureAndSaveToFileW(LPCWSTR pwszFileName, D3DXIMAGE_FILEFORMAT format);
	bool Capture(D3DSURFACE_DESC* desc, size_t* pByteLen, LPBYTE* pResult, UINT* cursorX, UINT* cursorY, AllocMemCallback allocator, void* param);
	void Deinit();
	~ScreenCapture();
};

#endif
