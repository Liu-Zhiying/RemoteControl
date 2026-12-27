// RemoteControlDialog.cpp: 实现文件
//

#include "RemoteClient.h"
#include "afxdialogex.h"
#include "ClientExt.h"
#include "NetworkThreadEntry.h"
#include "RemoteControlDialog.h"
#include "Server Files/ScreenCapture.h"
#include "Server Files/dbgprint.h"
#include "H264Decoder.h"
#include <d3d9.h>
#include <d3dx9tex.h>
#include <algorithm>

// CRemoteControlDialog 对话框

IMPLEMENT_DYNAMIC(CRemoteControlDialog, CDialogEx)

CRemoteControlDialog::CRemoteControlDialog(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_REMOTECTRL_DIALOG, pParent),
	pD3d9Obj(NULL), pDevice(NULL), pH264Decoder(nullptr),
	remoteControlController(*this),
	lButtonSetLast(false), mButtonSetLast(false), rButtonSetLast(false)
{
}

CRemoteControlDialog::~CRemoteControlDialog()
{
}

void CRemoteControlDialog::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
}

LRESULT CRemoteControlDialog::CRemoteControlController::OnThreadReady(WPARAM wParam, LPARAM lParam)
{
	switch (wParam)
	{
	case THREAD_READY_MSGLOOP:
	{
		//命令网络线程初始化SOCKET
		SocketInit(ServerInfo::ipAddress, ServerInfo::port);
		break;
	}
	case THREAD_READY_SOCKET_READY:
	{
		break;
	}
	case THREAD_READY_SOCKET_FAILED:
	{
		//socket报错
		dlg.MessageBox(_T("Socket operation error!"), _T("Operation Error:"), MB_OK);
		//关闭窗口
		dlg.EndDialog(0);
		break;
	}
	default:
	{
		break;
	}
	}
	return 0;
}


LRESULT CRemoteControlDialog::CRemoteControlController::OnMessageRecv(WPARAM wParam, LPARAM lParam)
{
	Message* pMessage = (Message*)wParam;
	if (pMessage != NULL)
	{
		if (!CControllerBase::DecryptoMessage(pMessage))
		{
			dlg.MessageBox(_T("Network package decrypto error!"), _T("Error:"), MB_OK);
			dlg.EndDialog(0);
			return 0;
		}

		if (pMessage->getTypeId() == Message::MessageTypeIds::MT_ImageType)
		{
			FrameInfo frameInfo = {};

			bytelen_t imageDataByteLen = 0;
			void* pImageData = NULL;
			bool restoreSurfaceOk = false;

			D3DLOCKED_RECT lockRectInfo = {};

			do
			{
				pImageData = ScreenImageTransHelper::getImageRawDataInMessage(*pMessage, &imageDataByteLen);
				if (pImageData == NULL ||
					!ScreenImageTransHelper::getFrontInfoInMessage(*pMessage, &frameInfo.width,
						&frameInfo.height, &frameInfo.cursorX, &frameInfo.cursorY))
					break;

				if (dlg.pH264Decoder == nullptr)
					break;

				LARGE_INTEGER frequency = {};
				LARGE_INTEGER start = {};
				LARGE_INTEGER end = {};

				QueryPerformanceFrequency(&frequency);
				QueryPerformanceCounter(&start);

				// 解码 H.264 裸流到 AVFrame（YUV420P 或硬件 transfer 后的 NV12）
				if (!dlg.pH264Decoder->decodeFrame(
					static_cast<const uint8_t*>(pImageData),
					static_cast<size_t>(imageDataByteLen)))
					break;

				int width = dlg.pH264Decoder->frameWidth();
				int height = dlg.pH264Decoder->frameHeight();
				if (width <= 0 || height <= 0)
					break;

				frameInfo.width = width;
				frameInfo.height = height;

				if (FAILED(dlg.pDevice->CreateOffscreenPlainSurface(width, height,
					D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &frameInfo.pSurface, NULL)))
					break;

				if (FAILED(frameInfo.pSurface->LockRect(&lockRectInfo, NULL, 0)))
				{
					frameInfo.pSurface->Release();
					frameInfo.pSurface = nullptr;
					break;
				}

				bool converted = dlg.pH264Decoder->convertFrameToBGRA(
					lockRectInfo.pBits, lockRectInfo.Pitch);

				frameInfo.pSurface->UnlockRect();

				QueryPerformanceCounter(&end);

				dbgprintf("Image decode time = %llu ms\n", (end.QuadPart - start.QuadPart) * 1000 / frequency.QuadPart);

				if (!converted)
				{
					frameInfo.pSurface->Release();
					frameInfo.pSurface = nullptr;
					break;
				}

				restoreSurfaceOk = true;
				InsertNewFrame(frameInfo);
			} while (false);

			if (!restoreSurfaceOk)
			{
				if (frameInfo.pSurface)
					frameInfo.pSurface->Release();
			}
		}
		else if (pMessage->getTypeId() == Message::MessageTypeIds::MT_WinKernelInfoType)
		{
			//开始请求远程桌面数据包更新
			Message* pMessage = CREATE_EMPTY_MESSAGE();
			pMessage->setTypeIdAndEmptyContent(Message::MessageTypeIds::MT_RemoteControlRequest);
			MessageSend(pMessage);
		}
		DESTROY_MESSAGE(pMessage);
	}
	return 0;
}


BEGIN_MESSAGE_MAP(CRemoteControlDialog, CDialogEx)
	ON_WM_DESTROY()
	ON_WM_TIMER()
	ON_MESSAGE(WM_THREADNOTIFY, OnThreadReady)
	ON_MESSAGE(WM_RECVMSG, OnMessageRecv)
	ON_WM_MOUSEMOVE()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONUP()
	ON_WM_MBUTTONDOWN()
	ON_WM_MBUTTONUP()
	ON_WM_RBUTTONUP()
	ON_WM_RBUTTONDOWN()
	ON_WM_LBUTTONDBLCLK()
	ON_WM_MBUTTONDBLCLK()
	ON_WM_XBUTTONDBLCLK()
	ON_WM_CHAR()
	ON_WM_KEYDOWN()
	ON_WM_KEYUP()
END_MESSAGE_MAP()

// CRemoteControlDialog 消息处理程序

BOOL CRemoteControlDialog::OnInitDialog()
{
	CDialogEx::OnInitDialog();
	// TODO:  在此添加额外的初始化

	// 创建 H.264 解码器（真正打开延迟到第一次解码时）
	pH264Decoder = new H264Decoder();

	int iStep = 0;

	do
	{
		RECT clientRect = {};
		clientRect.right = 1920;
		clientRect.bottom = 1080;
		AdjustWindowRectEx(&clientRect,
			(DWORD)GetWindowLongPtr(*this, GWL_STYLE), FALSE,
			(DWORD)GetWindowLongPtr(*this, GWL_EXSTYLE));

		SetWindowPos(NULL, 0, 0, clientRect.right - clientRect.left
			, clientRect.bottom - clientRect.top, SWP_NOMOVE);

		SetWindowLongPtr(this->GetSafeHwnd(), GWL_STYLE,
			GetWindowLongPtr(this->GetSafeHwnd(), GWL_STYLE) | WS_SIZEBOX);

		//创建专用的线程用于网络IO，使用Windows消息机制通讯
		if (!remoteControlController.InitNetworkThread())
			break;

		iStep = 1;
		//创建D3D9对象
		pD3d9Obj = Direct3DCreate9(DIRECT3D_VERSION);
		if (pD3d9Obj == NULL)
			break;

		iStep = 2;

		D3DPRESENT_PARAMETERS parameter = {};
		parameter.Windowed = TRUE;
		parameter.SwapEffect = D3DSWAPEFFECT_DISCARD;
		parameter.Flags = 0;
		parameter.MultiSampleType = D3DMULTISAMPLE_2_SAMPLES;
		parameter.hDeviceWindow = *this;
		//创建D3D9设备对象，优先硬件渲染
		if (FAILED(pD3d9Obj->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
			*this, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameter,
			&pDevice)) && FAILED(pD3d9Obj->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
				*this, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &parameter,
				&pDevice)))
			break;

		iStep = 3;

		if (!SetTimer(0, remoteControlController.GetUpdateIneterval(), NULL) || !SetTimer(1, 25, NULL))
			break;

		return TRUE;
	} while (false);

	switch (iStep)
	{
	case 0:
		this->MessageBox(_T("Network thread create failed\n"), _T("Error:"), MB_OK);
		break;
	case 1:
		this->MessageBox(_T("DirextX9 object create failed\n"), _T("Error:"), MB_OK);
		break;
	case 2:
		this->MessageBox(_T("DirextX9 device create failed\n"), _T("Error:"), MB_OK);
		break;
	case 3:
		this->MessageBox(_T("Create timer failed\n"), _T("Error:"), MB_OK);
		break;
	default:
		break;
	}

	return TRUE;  // return TRUE unless you set the focus to a control
	// 异常: OCX 属性页应返回 FALSE
}


void CRemoteControlDialog::OnDestroy()
{
	CDialogEx::OnDestroy();
	// TODO: 在此处添加消息处理程序代码

	//销毁网络线程
	remoteControlController.DeInitNetworkThread();

	//销毁 H.264 解码器
	if (pH264Decoder != nullptr)
	{
		delete pH264Decoder;
		pH264Decoder = nullptr;
	}

	//销毁D3d9设备对象
	if (pDevice != NULL)
		pDevice->Release();

	//销毁d3d9对象
	if (pD3d9Obj != NULL)
		pD3d9Obj->Release();
}


void CRemoteControlDialog::OnTimer(UINT_PTR nIDEvent)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值
	switch (nIDEvent)
	{
	case 0:
	{
		remoteControlController.UpdateFrameTime();
		break;   // 原代码缺少 break，会 fall-through 到 case 1
	}
	case 1:
	{
		remoteControlController.ClearTimeoutFrame();
		CRemoteControlController::FrameInfo info = remoteControlController.PopupFrame();
		if (info.pSurface != NULL)
		{
			/* 自适应窗口大小的逻辑保持原样，如需启用取消注释 */

			IDirect3DSurface9* pBackSurface = NULL;

			if (!FAILED(pDevice->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &pBackSurface)))
			{
				RECT sourceRect = { 0, 0, info.width, info.height };

				if (!FAILED(pDevice->StretchRect(info.pSurface, &sourceRect,
					pBackSurface, NULL, D3DTEXF_LINEAR)))
					pDevice->Present(NULL, NULL, NULL, NULL);
				pBackSurface->Release();
			}

			info.pSurface->Release();
		}
		break;
	}
	default:
	{
		break;
	}
	}

	CDialogEx::OnTimer(nIDEvent);
}

LRESULT CRemoteControlDialog::OnThreadReady(WPARAM wParam, LPARAM lParam)
{
	return remoteControlController.OnThreadReady(wParam, lParam);
}

LRESULT CRemoteControlDialog::OnMessageRecv(WPARAM wParam, LPARAM lParam)
{
	return remoteControlController.OnMessageRecv(wParam, lParam);
}

void CRemoteControlDialog::OnMouseMove(UINT nFlags, CPoint point)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值
	RECT clientRect = {};
	GetClientRect(&clientRect);

	SIZE clientSize = { clientRect.right - clientRect.left, clientRect.bottom - clientRect.top };
	SIZE frameSize = remoteControlController.GetFrameSize();

	if (frameSize.cx == 0 && frameSize.cy == 0)
		return CDialogEx::OnMouseMove(nFlags, point);

	double xPercent = (double)point.x / (double)clientSize.cx;
	double yPercent = (double)point.y / (double)clientSize.cy;

	CursorPos framePoint = {};
	Message* pMessage = CREATE_EMPTY_MESSAGE();
	framePoint.x = frameSize.cx * xPercent;
	framePoint.y = frameSize.cy * yPercent;
	pMessage->setContentAndTypeId(framePoint);
	remoteControlController.MessageSend(pMessage);

	bool lButtonSet = nFlags & MK_LBUTTON;
	bool rButtonSet = nFlags & MK_RBUTTON;
	bool mButtonSet = nFlags & MK_MBUTTON;

	// 只在按键状态变化时才发送按钮消息，避免每次移动都多发一条空消息
	if (lButtonSet != lButtonSetLast ||
		mButtonSet != mButtonSetLast ||
		rButtonSet != rButtonSetLast)
	{
		MouseButtonInfo info;
		pMessage = CREATE_EMPTY_MESSAGE();

		if (lButtonSet != lButtonSetLast)
		{
			if (lButtonSet) info.lButtonDown = 1;
			else            info.lButtonUp = 1;
		}
		if (mButtonSet != mButtonSetLast)
		{
			if (mButtonSet) info.mButtonDown = 1;
			else            info.mButtonUp = 1;
		}
		if (rButtonSet != rButtonSetLast)
		{
			if (rButtonSet) info.rButtonDown = 1;
			else            info.rButtonUp = 1;
		}

		pMessage->setContentAndTypeId(info);
		remoteControlController.MessageSend(pMessage);
	}

	lButtonSetLast = lButtonSet;
	mButtonSetLast = mButtonSet;
	rButtonSetLast = rButtonSet;

	CDialogEx::OnMouseMove(nFlags, point);
}

void CRemoteControlDialog::OnMouseButtonStatusChange(UINT nFlags, CPoint point)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值
	Message* pMessage = CREATE_EMPTY_MESSAGE();

	bool lButtonSet = nFlags & MK_LBUTTON;
	bool rButtonSet = nFlags & MK_RBUTTON;
	bool mButtonSet = nFlags & MK_MBUTTON;

	MouseButtonInfo info;

	if (lButtonSet != lButtonSetLast)
	{
		if (lButtonSet) info.lButtonDown = 1;
		else            info.lButtonUp = 1;
	}
	if (mButtonSet != mButtonSetLast)
	{
		if (mButtonSet) info.mButtonDown = 1;
		else            info.mButtonUp = 1;
	}
	if (rButtonSet != rButtonSetLast)
	{
		if (rButtonSet) info.rButtonDown = 1;
		else            info.rButtonUp = 1;
	}

	pMessage->setContentAndTypeId(info);
	remoteControlController.MessageSend(pMessage);

	lButtonSetLast = lButtonSet;
	mButtonSetLast = mButtonSet;
	rButtonSetLast = rButtonSet;
}

void CRemoteControlDialog::OnLButtonDown(UINT nFlags, CPoint point)
{
	OnMouseButtonStatusChange(nFlags, point);
	CDialogEx::OnLButtonDown(nFlags, point);
}

void CRemoteControlDialog::OnLButtonUp(UINT nFlags, CPoint point)
{
	OnMouseButtonStatusChange(nFlags, point);
	CDialogEx::OnLButtonUp(nFlags, point);
}

void CRemoteControlDialog::OnMButtonDown(UINT nFlags, CPoint point)
{
	OnMouseButtonStatusChange(nFlags, point);
	CDialogEx::OnMButtonDown(nFlags, point);
}

void CRemoteControlDialog::OnMButtonUp(UINT nFlags, CPoint point)
{
	OnMouseButtonStatusChange(nFlags, point);
	CDialogEx::OnMButtonUp(nFlags, point);
}

void CRemoteControlDialog::OnRButtonUp(UINT nFlags, CPoint point)
{
	OnMouseButtonStatusChange(nFlags, point);
	CDialogEx::OnRButtonUp(nFlags, point);
}

void CRemoteControlDialog::OnRButtonDown(UINT nFlags, CPoint point)
{
	OnMouseButtonStatusChange(nFlags, point);
	CDialogEx::OnRButtonDown(nFlags, point);
}

void CRemoteControlDialog::OnLButtonDblClk(UINT nFlags, CPoint point)
{
	Message* pMessage = CREATE_EMPTY_MESSAGE();
	MouseButtonInfo info;
	info.lButtonDbClick = 1;
	pMessage->setContentAndTypeId(info);
	remoteControlController.MessageSend(pMessage);
	CDialogEx::OnLButtonDblClk(nFlags, point);
}

void CRemoteControlDialog::OnMButtonDblClk(UINT nFlags, CPoint point)
{
	Message* pMessage = CREATE_EMPTY_MESSAGE();
	MouseButtonInfo info;
	info.mButtonDbClick = 1;
	pMessage->setContentAndTypeId(info);
	remoteControlController.MessageSend(pMessage);
	CDialogEx::OnMButtonDblClk(nFlags, point);
}

void CRemoteControlDialog::OnXButtonDblClk(UINT nFlags, UINT nButton, CPoint point)
{
	Message* pMessage = CREATE_EMPTY_MESSAGE();
	MouseButtonInfo info;
	info.rButtonDbClick = 1;
	pMessage->setContentAndTypeId(info);
	remoteControlController.MessageSend(pMessage);
	CDialogEx::OnXButtonDblClk(nFlags, nButton, point);
}

void CRemoteControlDialog::OnChar(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	Message* msg = CREATE_EMPTY_MESSAGE();
	CharInputInfo info = {};
	info._char = nChar;
	info.count = nRepCnt;
	msg->setContentAndTypeId(info);
	remoteControlController.MessageSend(msg);
	CDialogEx::OnChar(nChar, nRepCnt, nFlags);
}

BOOL CRemoteControlDialog::PreTranslateMessage(MSG* pMsg)
{
	// 拦截键盘按下消息
	if (pMsg->message == WM_KEYDOWN)
	{
		// 判断是否为回车键
		if (pMsg->wParam == VK_RETURN)
		{
			CRemoteControlDialog::OnKeyDown(pMsg->wParam,
				LOWORD(pMsg->lParam), HIWORD(pMsg->wParam));
			return TRUE;
		}
	}

	return CDialogEx::PreTranslateMessage(pMsg);
}

void CRemoteControlDialog::OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	Message* msg = CREATE_EMPTY_MESSAGE();
	VirtualKeyInfo info = {};
	info.vkCode = nChar;
	info.count = nRepCnt;
	info.isKeyDown = 1;
	msg->setContentAndTypeId(info);
	remoteControlController.MessageSend(msg);
}

void CRemoteControlDialog::OnKeyUp(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	Message* msg = CREATE_EMPTY_MESSAGE();
	VirtualKeyInfo info = {};
	info.vkCode = nChar;
	info.count = nRepCnt;
	info.isKeyUp = 1;
	msg->setContentAndTypeId(info);
	remoteControlController.MessageSend(msg);
}
