#include "ScreenCapture.h"

bool ScreenCapture::init()
{
	do
	{
		pDirectXObj = Direct3DCreate9(DIRECT3D_VERSION);
		if (pDirectXObj == NULL)
			break;

		D3DPRESENT_PARAMETERS parameter = {};
		parameter.Windowed = TRUE;
		parameter.SwapEffect = D3DSWAPEFFECT_DISCARD;
		parameter.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;

		if (FAILED(pDirectXObj->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
			GetDesktopWindow(), D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameter,
			&pDevice)) ||
			FAILED(pDirectXObj->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
				GetDesktopWindow(), D3DCREATE_SOFTWARE_VERTEXPROCESSING, &parameter,
				&pDevice)))
			break;

		IDirect3DSurface9* pSurface = NULL;

		D3DDISPLAYMODE mode;
		pDevice->GetDisplayMode(0, &mode);

		if (FAILED(pDevice->CreateOffscreenPlainSurface(mode.Width, mode.Height,
			D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &pSurface, NULL)))
			break;

		if (FAILED(pDevice->GetFrontBufferData(0, pSurface)))
			break;

		return true;

	} while (false);
	Deinit();
	return false;
} 

bool ScreenCapture::isInited()
{
	return pDirectXObj != NULL && pDevice != NULL && pSurface != NULL;
}

bool ScreenCapture::CaptureAndSaveToFileW(LPCWSTR pwszFileName, D3DXIMAGE_FILEFORMAT format)
{
	if (pwszFileName == NULL)
		return false;
	if (FAILED(pDevice->GetFrontBufferData(0, pSurface)))
		return false;
	return !FAILED(D3DXSaveSurfaceToFileW(pwszFileName, format, pSurface, NULL, NULL));
}

bool ScreenCapture::Capture(D3DSURFACE_DESC* desc, LPBYTE* pResult, AllocMemCallback allocator)
{
	if (desc == NULL || pResult == NULL || allocator == NULL)
		return false;
	bool success = false;
	do
	{
		if (FAILED(pDevice->GetFrontBufferData(0, pSurface)))
			break;
		pSurface->GetDesc(desc);
		D3DLOCKED_RECT lockInfo = {};
		if (!FAILED(pSurface->LockRect(&lockInfo, NULL, D3DLOCK_READONLY)))
		{
			*pResult = allocator(lockInfo.Pitch);
			if (*pResult != NULL)
			{
				success = true;
				memcpy(pResult, lockInfo.pBits, lockInfo.Pitch);
			}
			pSurface->UnlockRect();
		}
	} while (false);
	return success;
}

void ScreenCapture::Deinit()
{
	if (pSurface != NULL)
	{
		pSurface->Release();
		pSurface = NULL;
	}

	if (pDevice != NULL)
	{
		pDevice->Release();
		pDevice = NULL;
	}

	if (pDirectXObj != NULL)
	{
		pDirectXObj->Release();
		pDirectXObj = NULL;
	}
}
