// RemoteControlDialog.cpp: 实现文件
//

#include "RemoteClient.h"
#include "afxdialogex.h"
#include "ClientExt.h"
#include "NetworkThreadEntry.h"
#include "RemoteControlDialog.h"
#include "Server Files/ScreenCapture.h"
#include <d3d9.h>
#include <d3dx9tex.h>
#include <algorithm>
#include <turbojpeg.h>

bool ReadJpegUsingLibJpegTurbo(UINT32* dest, LPVOID pJpeg, SIZE_T pJpegByteLen)
{
	int width = 0;
	int height = 0;

	tjhandle handle = NULL;

	bool isOk = false;
	do
	{
		handle = tjInitDecompress();
		if (handle == NULL)
			break;

		if (tjDecompressHeader(handle, (unsigned char*)pJpeg, (unsigned long)pJpegByteLen, &width, &height))
			break;

		if (tjDecompress2(handle, (unsigned char*)pJpeg, (unsigned long)pJpegByteLen,
			(unsigned char*)dest, width, 0, height, TJPF_RGBA, TJFLAG_FASTDCT))
			break;

		isOk = true;

	} while (false);

	if (handle != NULL)
		tjDestroy(handle);

	return isOk;
}

// CRemoteControlDialog 对话框

IMPLEMENT_DYNAMIC(CRemoteControlDialog, CDialogEx)

CRemoteControlDialog::CRemoteControlDialog(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_REMOTECTRL_DIALOG, pParent),
	pD3d9Obj(NULL), pDevice(NULL), remoteControlController(*this),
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

				RECT srcRect = { 0,0,frameInfo.width,frameInfo.height };

				if (FAILED(dlg.pDevice->CreateOffscreenPlainSurface(frameInfo.width, frameInfo.height,
					D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &frameInfo.pSurface, NULL)))
					break;

				LARGE_INTEGER frequency = {};
				LARGE_INTEGER start = {};
				LARGE_INTEGER end = {};

				QueryPerformanceFrequency(&frequency);
				QueryPerformanceCounter(&start);

				if (FAILED(frameInfo.pSurface->LockRect(&lockRectInfo, NULL, 0)))
					break;

				if (!ReadJpegUsingLibJpegTurbo((UINT32*)lockRectInfo.pBits, pImageData, imageDataByteLen))
					break;

				frameInfo.pSurface->UnlockRect();

				QueryPerformanceCounter(&end);

				printf("Image restore time used %llu ms\n", (end.QuadPart - start.QuadPart) * 1000 / frequency.QuadPart);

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

		SetWindowLongPtr(this->GetSafeHwnd(), GWL_STYLE, GetWindowLongPtr(this->GetSafeHwnd(), GWL_STYLE) | WS_SIZEBOX);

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
	}
	case 1:
	{
		remoteControlController.ClearTimeoutFrame();
		CRemoteControlController::FrameInfo info = remoteControlController.PopupFrame();
		if (info.pSurface != NULL)
		{
			/*
			RECT clientTargetRect = {}, screenRect = {}, clientRect = {};
			UINT tempWidth = 0, tempHeight = 0;

			clientTargetRect.left = 0;
			clientTargetRect.top = 0;
			clientTargetRect.right = 100;
			clientTargetRect.bottom = 100;

			AdjustWindowRectEx(&clientTargetRect, (DWORD)GetWindowLongPtr(*this, GWL_STYLE),
				FALSE, (DWORD)GetWindowLongPtr(*this, GWL_EXSTYLE));

			screenRect.right = GetSystemMetrics(SM_CXFULLSCREEN)
				- (clientTargetRect.right - clientTargetRect.left);
			screenRect.bottom = GetSystemMetrics(SM_CYFULLSCREEN)
				- (clientTargetRect.bottom - clientTargetRect.top);

			if (info.width <= screenRect.right && info.height < screenRect.bottom)
			{
				clientTargetRect.left = 0;
				clientTargetRect.top = 0;
				clientTargetRect.right = info.width;
				clientTargetRect.bottom = info.height;
			}
			else
			{
				bool calculateSwitch = info.height > info.width ? true : false;

				double targetPrecent = (double)info.height / info.width;
				double desktopPrecent = (double)screenRect.bottom / screenRect.right;

				if (targetPrecent > desktopPrecent)
				{
					tempHeight = screenRect.bottom;
					tempWidth = (INT)((double)tempHeight / targetPrecent);
				}
				else
				{
					tempWidth = screenRect.right;
					tempHeight = (INT)((double)tempWidth * targetPrecent);
				}

				clientTargetRect.right = tempWidth;
				clientTargetRect.bottom = tempHeight;
				clientTargetRect.left = 0;
				clientTargetRect.top = 0;
			}

			AdjustWindowRectEx(&clientTargetRect, (DWORD)GetWindowLongPtr(*this, GWL_STYLE),
				FALSE, (DWORD)GetWindowLongPtr(*this, GWL_EXSTYLE));

			clientTargetRect.right = (clientTargetRect.right - clientTargetRect.left);
			clientTargetRect.bottom = (clientTargetRect.bottom - clientTargetRect.top);
			clientTargetRect.left = 0;
			clientTargetRect.top = 0;

			::GetClientRect(*this, &clientRect);
			if (clientRect.right != clientTargetRect.right ||
				clientRect.bottom != clientTargetRect.bottom)
			{
				SetWindowPos(NULL, 0, 0, clientTargetRect.right, clientTargetRect.bottom, SWP_NOMOVE);
			}

			*/

			HDC hSurfaceDC = 0;
			IDirect3DSurface9* pBackSurface = NULL;

			if (!FAILED(pDevice->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &pBackSurface)))
			{
				D3DSURFACE_DESC desc;
				pBackSurface->GetDesc(&desc);

				//clientTargetRect.right = desc.Width;
				//clientTargetRect.bottom = desc.Height;

				RECT sourceRect = { 0,0,info.width,info.height };

				if (!FAILED(pDevice->StretchRect(info.pSurface, &sourceRect, pBackSurface, NULL, D3DTEXF_LINEAR)))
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

	MouseButtonInfo info;
	pMessage = CREATE_EMPTY_MESSAGE();

	if (lButtonSet != lButtonSetLast)
	{
		if (lButtonSet)
			info.lButtonDown = 1;
		else
			info.lButtonUp = 1;
	}

	if (mButtonSet != mButtonSetLast)
	{
		if (mButtonSet)
			info.mButtonDown = 1;
		else
			info.mButtonUp = 1;
	}

	if (rButtonSet != rButtonSetLast)
	{
		if (rButtonSet)
			info.rButtonDown = 1;
		else
			info.rButtonUp = 1;
	}

	pMessage->setContentAndTypeId(info);

	remoteControlController.MessageSend(pMessage);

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
		if (lButtonSet)
			info.lButtonDown = 1;
		else
			info.lButtonUp = 1;
	}

	if (mButtonSet != mButtonSetLast)
	{
		if (mButtonSet)
			info.mButtonDown = 1;
		else
			info.mButtonUp = 1;
	}

	if (rButtonSet != rButtonSetLast)
	{
		if (rButtonSet)
			info.rButtonDown = 1;
		else
			info.rButtonUp = 1;
	}
	pMessage->setContentAndTypeId(info);

	remoteControlController.MessageSend(pMessage);

	lButtonSetLast = lButtonSet;
	mButtonSetLast = mButtonSet;
	rButtonSetLast = rButtonSet;
}

void CRemoteControlDialog::OnLButtonDown(UINT nFlags, CPoint point)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值

	OnMouseButtonStatusChange(nFlags, point);

	CDialogEx::OnLButtonDown(nFlags, point);
}

void CRemoteControlDialog::OnLButtonUp(UINT nFlags, CPoint point)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值

	OnMouseButtonStatusChange(nFlags, point);

	CDialogEx::OnLButtonUp(nFlags, point);
}

void CRemoteControlDialog::OnMButtonDown(UINT nFlags, CPoint point)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值

	OnMouseButtonStatusChange(nFlags, point);

	CDialogEx::OnMButtonDown(nFlags, point);
}

void CRemoteControlDialog::OnMButtonUp(UINT nFlags, CPoint point)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值

	OnMouseButtonStatusChange(nFlags, point);

	CDialogEx::OnMButtonUp(nFlags, point);
}

void CRemoteControlDialog::OnRButtonUp(UINT nFlags, CPoint point)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值

	OnMouseButtonStatusChange(nFlags, point);

	CDialogEx::OnRButtonUp(nFlags, point);
}

void CRemoteControlDialog::OnRButtonDown(UINT nFlags, CPoint point)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值

	OnMouseButtonStatusChange(nFlags, point);

	CDialogEx::OnRButtonDown(nFlags, point);
}

void CRemoteControlDialog::OnLButtonDblClk(UINT nFlags, CPoint point)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值

	Message* pMessage = CREATE_EMPTY_MESSAGE();

	MouseButtonInfo info;

	info.lButtonDbClick = 1;

	pMessage->setContentAndTypeId(info);

	remoteControlController.MessageSend(pMessage);

	CDialogEx::OnLButtonDblClk(nFlags, point);
}

void CRemoteControlDialog::OnMButtonDblClk(UINT nFlags, CPoint point)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值

	Message* pMessage = CREATE_EMPTY_MESSAGE();

	MouseButtonInfo info;

	info.mButtonDbClick = 1;

	pMessage->setContentAndTypeId(info);

	remoteControlController.MessageSend(pMessage);

	CDialogEx::OnMButtonDblClk(nFlags, point);
}

void CRemoteControlDialog::OnXButtonDblClk(UINT nFlags, UINT nButton, CPoint point)
{
	// 该功能要求使用 Windows 2000 或更高版本。
	// 符号 _WIN32_WINNT 和 WINVER 必须 >= 0x0500。
	// TODO: 在此添加消息处理程序代码和/或调用默认值

	Message* pMessage = CREATE_EMPTY_MESSAGE();

	MouseButtonInfo info;

	info.rButtonDbClick = 1;

	pMessage->setContentAndTypeId(info);

	remoteControlController.MessageSend(pMessage);

	CDialogEx::OnXButtonDblClk(nFlags, nButton, point);
}

void CRemoteControlDialog::OnChar(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值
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
	// TODO: 在此添加专用代码和/或调用基类
	/*
	if (pMsg->message == WM_KEYDOWN || pMsg->message == WM_KEYUP)
	{
		MSG msgCopy = *pMsg;
		::TranslateMessage(&msgCopy);
	}

	if (pMsg->message == WM_CHAR)
	{
		CRemoteControlDialog::OnChar((UINT)pMsg->wParam, (UINT)LOWORD(pMsg->lParam), (UINT)HIWORD(pMsg->lParam));
		return TRUE;  // 阻止继续分发
	}
	*/
	// 拦截键盘按下消息
	if (pMsg->message == WM_KEYDOWN)
	{
		// 判断是否为回车键
		if (pMsg->wParam == VK_RETURN)
		{
			CRemoteControlDialog::OnKeyDown(pMsg->wParam, LOWORD(pMsg->lParam), HIWORD(pMsg->wParam));
			return TRUE;
		}
	}

	return CDialogEx::PreTranslateMessage(pMsg);
}

void CRemoteControlDialog::OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值
	Message* msg = CREATE_EMPTY_MESSAGE();

	VirtualKeyInfo info = {};

	info.vkCode = nChar;
	info.count = nRepCnt;
	info.isKeyDown = 1;

	msg->setContentAndTypeId(info);

	remoteControlController.MessageSend(msg);

	//CDialogEx::OnKeyDown(nChar, nRepCnt, nFlags);
}

void CRemoteControlDialog::OnKeyUp(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值
	Message* msg = CREATE_EMPTY_MESSAGE();

	VirtualKeyInfo info = {};

	info.vkCode = nChar;
	info.count = nRepCnt;
	info.isKeyUp = 1;

	msg->setContentAndTypeId(info);

	remoteControlController.MessageSend(msg);

	//CDialogEx::OnKeyUp(nChar, nRepCnt, nFlags);
}
