#include "ScreenCapture.h"
#include "dbgprint.h"
#include <turbojpeg.h>
#include <cryptopp/crc.h>

bool ScreenCapture::DrawCursor(UINT* cursorX, UINT* cursorY)
{
	CURSORINFO cursorInfo = {};
	cursorInfo.cbSize = sizeof cursorInfo;
	int step = 0;
	bool success = false;
	HDC hSurfaceDC = NULL;
	do
	{
		if (!GetCursorInfo(&cursorInfo) || cursorInfo.hCursor == NULL)
			break;

		if (cursorX != NULL)
			*cursorX = cursorInfo.ptScreenPos.x;
		if (cursorY != NULL)
			*cursorY = cursorInfo.ptScreenPos.y;

		if (FAILED(pSurface->GetDC(&hSurfaceDC)))
			break;
		step = 1;
		if (!DrawIcon(hSurfaceDC, cursorInfo.ptScreenPos.x, cursorInfo.ptScreenPos.y,
			cursorInfo.hCursor))
			break;
		success = true;
	} while (false);
	switch (step)
	{
	case 1:
		pSurface->ReleaseDC(hSurfaceDC);
	default:
		break;
	}
	return success;
}

bool ScreenCapture::init()
{
	do
	{
		//创建DirectX9对象
		pDirectXObj = Direct3DCreate9(DIRECT3D_VERSION);
		if (pDirectXObj == NULL)
			break;

		D3DPRESENT_PARAMETERS parameter = {};
		parameter.Windowed = TRUE;
		parameter.SwapEffect = D3DSWAPEFFECT_DISCARD;
		parameter.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
		// 创建 DirectX9 设备对象，优先创建硬件渲染对象
		if (FAILED(pDirectXObj->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
			GetDesktopWindow(), D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameter,
			&pDevice)) &&
			FAILED(pDirectXObj->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
				GetDesktopWindow(), D3DCREATE_SOFTWARE_VERTEXPROCESSING, &parameter,
				&pDevice)))
			break;

		//创建Surface
		D3DDISPLAYMODE mode;
		pDevice->GetDisplayMode(0, &mode);

		

		if (FAILED(pDevice->CreateOffscreenPlainSurface(mode.Width, mode.Height,
			D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &pSurface, NULL)))
			break;
		//测试读取数据
		if (FAILED(pDevice->GetFrontBufferData(0, pSurface)))
			break;

		return true;
	} while (false);
	deinit();
	return false;
}

bool ScreenCapture::isInited()
{
	return pDirectXObj != NULL && pDevice != NULL && pSurface != NULL;
}

bool ScreenCapture::captureAndSaveToFileW(LPCWSTR pwszFileName, D3DXIMAGE_FILEFORMAT format)
{
	if (!isInited() || pwszFileName == NULL)
		return false;
	if (FAILED(pDevice->GetFrontBufferData(0, pSurface)))
		return false;
	if (!DrawCursor(NULL, NULL))
		return false;
	return !FAILED(D3DXSaveSurfaceToFileW(pwszFileName, format, pSurface, NULL, NULL));
}

bool ScreenCapture::capture(D3DSURFACE_DESC* desc, bytelen_t* pByteLen, LPBYTE* pResult, UINT* cursorX, UINT* cursorY, AllocMemCallback allocator, void* param)
{
	if (!isInited())
		return false;
	if (allocator == NULL || pByteLen == NULL)
		return false;
	bool success = false;
	tjhandle handle = NULL;
	unsigned char* pJpegBuf = NULL;
	unsigned long pJpegBufByteLen = 0;
	D3DLOCKED_RECT lockRectInfo = {};
	int step = 0;
	do
	{
		

		if (FAILED(pDevice->GetFrontBufferData(0, pSurface)))
			break;

		

		D3DSURFACE_DESC _desc = {};

		if (!DrawCursor(cursorX, cursorY))
			break;

		if (FAILED(pSurface->GetDesc(&_desc)))
			break;

		if (desc != NULL)
			*desc = _desc;

		if (pResult == NULL)
			break;

		if (FAILED(pSurface->LockRect(&lockRectInfo, NULL, 0)))
			break;

		step = 1;

		tjhandle handle = tjInitCompress();
		if (handle == NULL)
			break;

		step = 2;

		ULONGLONG start = GetTickCount64();

		if (tjCompress2(handle, (unsigned char*)lockRectInfo.pBits, _desc.Width,
			0, _desc.Height, TJPF_RGBA, &pJpegBuf, &pJpegBufByteLen, TJSAMP_444,
			70, TJFLAG_FASTDCT) ||
			pJpegBuf == NULL)
			break;

		step = 3;

		*pByteLen = pJpegBufByteLen;
		*pResult = allocator(pJpegBufByteLen, param);
		memcpy(*pResult, pJpegBuf, pJpegBufByteLen);

		success = true;
	} while (false);

	switch (step)
	{
	case 3:
		tjFree(pJpegBuf);
	case 2:
		tjDestroy(handle);
	case 1:
		pSurface->UnlockRect();
	default:
		break;
	}

	return success;
}

void ScreenCapture::deinit()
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

ScreenCapture::~ScreenCapture()
{
	deinit();
}


bool ScreenImageTransHelper::fillMessageWithImage(Message& msg, ScreenCapture& capturer)
{
	bytelen_t byteLen;
	D3DSURFACE_DESC dest;
	uint32_t cursorX = 0, cursorY = 0;
	uint8_t* pResult = NULL;
	bool result = capturer.capture(&dest, &byteLen, &pResult, &cursorX, &cursorY, &ScreenImageTransHelper::messageAllocCallback, &msg);
	if (result)
	{

		uint32_t* pFront = (uint32_t*)msg.getContentPtr();
		pFront[0] = dest.Width;
		pFront[1] = dest.Height;
		pFront[2] = cursorX;
		pFront[3] = cursorY;
		msg.setTypeId(Message::MessageTypeIds::MT_ImageType);
		msg.setCrc32();
	}
	else
	{
		msg.setContentByteLen(0);
	}
	return result;
}

bool ScreenImageTransHelper::getFrontInfoInMessage(Message& msg, int32_t* pWidth, int32_t* pHeight,
	int32_t* pX, int32_t* pY)
{
	bytelen_t contentLen = 0;
	if (msg.getTypeId() == Message::MessageTypeIds::MT_ImageType
		&& msg.getContentByteLen() > 4 * sizeof(uint32_t))
	{
		uint32_t* pFront = (uint32_t*)msg.getContentPtr();
		if (pWidth != NULL)
			*pWidth = pFront[0];
		if (pHeight != NULL)
			*pHeight = pFront[1];
		if (pX != NULL)
			*pX = pFront[2];
		if (pY != NULL)
			*pY = pFront[3];
		return true;
	}
	return false;
}

void* ScreenImageTransHelper::getImageRawDataInMessage(Message& msg, bytelen_t* pByteLen)
{
	void* pContent = msg.getContentPtr();
	bytelen_t contentLen = msg.getContentByteLen();

	if (msg.getTypeId() == Message::MessageTypeIds::MT_ImageType
		&& contentLen > 4 * sizeof(uint32_t))
	{
		if (pByteLen != NULL)
			*pByteLen = contentLen - 4 * sizeof(uint32_t);

		return (uint8_t*)pContent + 4 * sizeof(uint32_t);
	}
	return NULL;
}

uint8_t* ScreenImageTransHelper::messageAllocCallback(bytelen_t byteLen, void* param)
{
	Message* pMsg = (Message*)param;
	pMsg->setContentByteLen(byteLen + 4 * sizeof(uint32_t));
	return (uint8_t*)pMsg->getContentPtr() + 4 * sizeof(uint32_t);
}
