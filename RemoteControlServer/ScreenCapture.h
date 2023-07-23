#ifndef __SCREEN_CAPTURE_H
#define __SCREEN_CAPTURE_H

#include <d3d9.h>
#include <d3dx9tex.h>

class ScreenCapture
{
	IDirect3D9* pDirectXObj;
	IDirect3DDevice9* pDevice;
	IDirect3DSurface9* pSurface;
	static ScreenCapture capturer;
	ScreenCapture() : pDirectXObj(NULL), pDevice(NULL), pSurface(NULL) {}

public:
	using AllocMemCallback = LPBYTE(*)(size_t byteLen);
	bool init();
	bool isInited();
	bool CaptureAndSaveToFileW(LPCWSTR pwszFileName, D3DXIMAGE_FILEFORMAT format);
	bool Capture(D3DSURFACE_DESC* desc, LPBYTE* pResult, AllocMemCallback allocator);
	void Deinit();
};

#endif
