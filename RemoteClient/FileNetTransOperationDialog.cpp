// CFileNetTransOperationDialog.cpp: 实现文件
//

#include "RemoteClient.h"
#include "afxdialogex.h"
#include "FileNetTransOperationDialog.h"
#include "RemoteOperationDialog.h"
#include "NetworkThreadEntry.h"
#include "FileNetTransOperationProgressCallback.h"
#include "ClientExt.h"

// CFileNetTransOperationDialog 对话框

IMPLEMENT_DYNAMIC(CFileNetTransOperationDialog, CDialogEx)

CFileNetTransOperationDialog::CFileNetTransOperationDialog(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_PROGRESS_DIALOG, pParent), hNetworkThread(NULL), isSend(false), noticeWnd(NULL), canceled(false), finished(false)
{}

CFileNetTransOperationDialog::~CFileNetTransOperationDialog()
{}

void CFileNetTransOperationDialog::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_PROGESSTEXT, status);
	DDX_Control(pDX, IDC_CANCELPROGEESS, cancel);
}


BEGIN_MESSAGE_MAP(CFileNetTransOperationDialog, CDialogEx)
	ON_MESSAGE(WM_RECVFILES_RESULT, OnTransResult)
	ON_MESSAGE(WM_SENDFILES_RESULT, OnTransResult)
	ON_MESSAGE(WM_THREADNOTIFY, OnThreadReady)
	ON_MESSAGE(WM_RECVMSG, OnMessageRecv)
	ON_MESSAGE(WM_CONTINUE_PROGRESS, OnContinueProgress)
	ON_MESSAGE(WM_SHOW_PROGRESS, OnShowProgress)
	ON_MESSAGE(WM_RETRY_PROGRESS, OnRetryProgress)
	ON_MESSAGE(WM_END_DIALOG, OnEndDialog)
	ON_WM_DESTROY()
	ON_BN_CLICKED(IDC_CANCELPROGEESS, &CFileNetTransOperationDialog::OnBnClickedCancelprogeess)
	ON_WM_SYSCOMMAND()
	ON_WM_GETMINMAXINFO()
END_MESSAGE_MAP()


// CFileNetTransOperationDialog 消息处理程序

void CFileNetTransOperationDialog::OnSysCommand(UINT nID, LPARAM lParam)
{
	if ((nID & 0xFFF0) == SC_CLOSE)
	{
		// 在这里可以直接 return 来阻止关闭，或者弹出确认框
		return;
	}
	CDialogEx::OnSysCommand(nID, lParam);
}

void CFileNetTransOperationDialog::OnDestroy()
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值
	//释放字体
	font.DeleteObject();
	//退出线程
	if (hNetworkThread != INVALID_HANDLE_VALUE)
		DestroyNetworkThread(hNetworkThread);
	::PostMessage(noticeWnd, WM_FLUSH, 0, 0);
	CDialogEx::OnDestroy();
}

void CFileNetTransOperationDialog::OnBnClickedCancelprogeess()
{
	canceled = true;
}

void CFileNetTransOperationDialog::OnGetMinMaxInfo(MINMAXINFO* lpMMI)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值

	lpMMI->ptMinTrackSize.x = 350;
	lpMMI->ptMinTrackSize.y = 150;

	//CDialogEx::OnGetMinMaxInfo(lpMMI);
}
BOOL CFileNetTransOperationDialog::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	ModifyStyle(WS_SYSMENU, 0);

	// TODO:  在此添加额外的初始化

	int iStep = 0;
	do
	{
		RECT statusRect;
		status.GetClientRect(&statusRect);
		//字体初始化
		if (!font.CreateFont(16
			, 0, 0, 0, 0, 0, 0, 0, GB2312_CHARSET, 0, 0, 0, 0, _T("宋体")))
			break;
		status.SetFont(&font);

		iStep = 1;

		//创建专用的线程用于网络IO，使用Windows消息机制通讯
		hNetworkThread = CreateNetworkThread(GetSafeHwnd());
		if (hNetworkThread == INVALID_HANDLE_VALUE)
			break;
		CString msgBoxText = isSend ? _T("Upload") : _T("Download");
		msgBoxText += _T(" files");
		SetWindowText(msgBoxText);

		return TRUE;

	} while (false);

	switch (iStep)
	{
	case 0:
		this->MessageBox(_T("Font initiailization failed!"), _T("Error:"), MB_OK);
		break;
	case 1:
		this->MessageBox(_T("Network thread initialization failed!"), _T("Error:"), MB_OK);
		break;
	}

	EndDialog(0);
	return FALSE;
	// 异常: OCX 属性页应返回 FALSE
}

LRESULT CFileNetTransOperationDialog::OnThreadReady(WPARAM wParam, LPARAM lParam)
{
	switch (wParam)
	{
	case THREAD_READY_MSGLOOP:
	{
		//命令网络线程初始化SOCKET
		PostThreadMessage(GetThreadId(hNetworkThread), WM_INITSOCKET, ServerInfo::ipAddress, ServerInfo::port);
		break;
	}
	case THREAD_READY_SOCKET_READY:
	{
		break;
	}
	case THREAD_READY_SOCKET_FAILED:
	{
		if (!finished)
		{
			//socket报错
			this->MessageBox(_T("Socket operation error!"), _T("Operation Error:"), MB_OK);
			//关闭窗口
			EndDialog(0);
		}
		break;
	}
	default:
	{
		break;
	}
	}
	return 0;
}

LRESULT CFileNetTransOperationDialog::OnMessageRecv(WPARAM wParam, LPARAM lParam)
{
	Message* msg = (Message*)wParam;
	if (msg != NULL)
	{
		if (!CControllerBase::DecryptoMessage(msg))
		{
			MessageBox(_T("Network package decrypto error!"), _T("Error:"), MB_OK);
			EndDialog(0);
			return 0;
		}

		if (msg->getTypeId() == Message::MessageTypeIds::MT_WinKernelInfoType)
		{
			std::wstring* pRemotePath = CREATE_EMPTY_PATH();
			std::wstring* pLocalPath = CREATE_EMPTY_PATH();

			*pRemotePath = remotePathRoot;
			*pLocalPath = pathRoot;

			PostThreadMessage(GetThreadId(hNetworkThread), isSend ? WM_SENDFILES : WM_RECVFILES, (WPARAM)pRemotePath, (LPARAM)pLocalPath);
		}

		DESTROY_MESSAGE(msg);
	}

	return 0;
}

LRESULT CFileNetTransOperationDialog::OnTransResult(WPARAM wParam, LPARAM lParam)
{
	finished = true;

	if (canceled)
		return 0;

	switch (wParam)
	{
	case TRANS_FUNCTION_RESULT:
	{
		if (lParam == ERROR_SUCCESS)
		{
			CString msgText = isSend ? _T("Upload") : _T("Download");
			msgText += _T(" file(s) successfully.");
			MessageBox(msgText, _T("Notice:"), MB_OK);
		}
		else
		{
			CString msgText;
			msgText.Format(_T("%s file(s) failed, err code = %u"), isSend ? _T("Upload") : _T("Download"), (DWORD)lParam);
			MessageBox(msgText, _T("Notice:"), MB_OK);
		}
		break;
	}
	default:
	{
		CString msgText;
		msgText.Format(_T("%s file(s) failed, err code = %u"), isSend ? _T("Upload") : _T("Download"), (DWORD)lParam);
		MessageBox(msgText, _T("Notice:"), MB_OK);
	}
	}

	EndDialog(0);

	return 0;
}

LRESULT CFileNetTransOperationDialog::OnContinueProgress(WPARAM wParam, LPARAM lParam)
{
	if (canceled)
	{
		PostMessage(WM_END_DIALOG, 0, 0);
		return false;
	}
	else
	{
		return true;
	}
}

LRESULT CFileNetTransOperationDialog::OnShowProgress(WPARAM wParam, LPARAM lParam)
{
	CString* pStatusText = (CString*)wParam;
	status.SetWindowText(*pStatusText);
	return 0;
}

LRESULT CFileNetTransOperationDialog::OnRetryProgress(WPARAM wParam, LPARAM lParam)
{
	CString* pMsgText = (CString*)wParam;
	return MessageBox(*pMsgText, _T("Error:"), MB_OKCANCEL) == MB_OK;
}

LRESULT CFileNetTransOperationDialog::OnEndDialog(WPARAM wParam, LPARAM lParam)
{
	EndDialog(0);
	return LRESULT();
}

