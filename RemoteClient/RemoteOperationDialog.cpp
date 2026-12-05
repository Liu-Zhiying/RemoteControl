// RemoteOperationDialog.cpp: 实现文件
//

#include "RemoteClient.h"
#include "afxdialogex.h"
#include "RemoteOperationDialog.h"
#include "NetworkThreadEntry.h"
#include "ClientExt.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif


// CRemoteOperationDialog 对话框

IMPLEMENT_DYNAMIC(CRemoteOperationDialog, CDialogEx)

CRemoteOperationDialog::CRemoteOperationDialog(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_PROGRESS_DIALOG, pParent),
	  hNetworkThread(INVALID_HANDLE_VALUE),
	  pFileList(NULL),
	  finished(false),
	  noticeWnd(NULL),
	  canceled(false),
	  operation(CFileTransDialog::CFileOperationController::Operations::NoOperation)
{}

CRemoteOperationDialog::~CRemoteOperationDialog()
{
}

void CRemoteOperationDialog::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_PROGESSTEXT, status);
	DDX_Control(pDX, IDC_CANCELPROGEESS, cancel);
}

BEGIN_MESSAGE_MAP(CRemoteOperationDialog, CDialogEx)
	ON_MESSAGE(WM_THREADNOTIFY, OnThreadReady)
	ON_MESSAGE(WM_RECVMSG, OnMessageRecv)
	ON_WM_DESTROY()
	ON_BN_CLICKED(IDC_CANCELPROGEESS, &CRemoteOperationDialog::OnBnClickedCancelprogeess)
	ON_WM_SYSCOMMAND()
	ON_WM_GETMINMAXINFO()
END_MESSAGE_MAP()

LPCTSTR CRemoteOperationDialog::GetOperationString()
{
	switch (operation)
	{
	case CFileTransDialog::CFileOperationController::Operations::Copy:
		return _T("Copy");
	case CFileTransDialog::CFileOperationController::Operations::Delete:
		return _T("Delete");
	case CFileTransDialog::CFileOperationController::Operations::Cut:
		return _T("Cut");
	default:
		return _T("");
	}
}

FileOperationRequest::FileOperations CRemoteOperationDialog::GetOperationCode()
{
	switch (operation)
	{
	case CFileTransDialog::CFileOperationController::Operations::Delete:
		return FileOperationRequest::FileOperations::FO_Delete;
	case CFileTransDialog::CFileOperationController::Operations::Copy:
		return FileOperationRequest::FileOperations::FO_Copy;
	case CFileTransDialog::CFileOperationController::Operations::Cut:
		return FileOperationRequest::FileOperations::FO_Move;
	default:
		throw std::exception("no operation code!");
	}
}

void CRemoteOperationDialog::OnSysCommand(UINT nID, LPARAM lParam)
{
	if ((nID & 0xFFF0) == SC_CLOSE)
	{
		// 在这里可以直接 return 来阻止关闭，或者弹出确认框
		return;
	}
	CDialogEx::OnSysCommand(nID, lParam);
}

void CRemoteOperationDialog::OnDestroy()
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

LRESULT CRemoteOperationDialog::OnThreadReady(WPARAM wParam, LPARAM lParam)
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
		itor = pFileList->begin();

		FileOperationRequest request;
		request.src = *itor;
		request.dest = destPath;
		request.verb.flags = FileOperationRequest::FileOperationFlags::FOF_ShowProgess;
		request.verb.operation = GetOperationCode();

		Message* msg = CREATE_EMPTY_MESSAGE();
		msg->setContentAndTypeId(request);

		std::wstring statusText = L"Start ";
		statusText += GetOperationString();
		statusText += L" ";
		statusText += *itor;
		status.SetWindowText(statusText.c_str());

		PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)msg, 0);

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

LRESULT CRemoteOperationDialog::OnMessageRecv(WPARAM wParam, LPARAM lParam)
{
	Message* msg = (Message*)wParam;
	if (msg != NULL)
	{
		switch (msg->getTypeId())
		{
		case Message::MessageTypeIds::MT_FileOperationResponseType:
		{
			FileOperationResponse response;
			response.parseFromRawData(msg->getContentPtr(), msg->getContentByteLen());

			if (response.basicInfo.status ==
				FileOperationResponse::FileOperationResponseStatus::FORS_Ok)
			{
				CString statusText = (response.sourceFileName + _T(" is ") + GetOperationString() + _T("ed")).c_str();
				status.SetWindowText(statusText);
			}

			if (response.basicInfo.status &
				FileOperationResponse::FileOperationResponseStatus::FORS_CanRetry)
			{
				std::wstring filename;

				if (response.basicInfo.status &
					FileOperationResponse::FileOperationResponseStatus::FORS_Failed)
				{
					filename = response.sourceFileName;

					CString msgBoxText = GetOperationString();
					msgBoxText += (_T(" ") + filename + _T(" failed, retry?")).c_str();
					int ret = this->MessageBox(msgBoxText, _T("Error:"), MB_YESNO);

					OperationAnswer answer = {};
					answer.operationAnswer =
						(ret == IDYES) ? OperationAnswer::OA_Retry : OperationAnswer::OA_Skip;
					Message* sndMsg = CREATE_EMPTY_MESSAGE();

					sndMsg->setContentAndTypeId(answer);

					PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)sndMsg, 0);
				}

				if (response.basicInfo.status &
					FileOperationResponse::FileOperationResponseStatus::FORS_RemoveSource)
				{
					filename = response.sourceFileName;

					CString msgBoxText = L"Remove source";
					msgBoxText += (_T(" ") + filename + _T(" failed, retry?")).c_str();
					int ret = this->MessageBox(msgBoxText, _T("Error:"), MB_YESNO);

					OperationAnswer answer = {};
					answer.operationAnswer =
						(ret == IDYES) ? OperationAnswer::OA_Retry : OperationAnswer::OA_Skip;
					Message* sndMsg = CREATE_EMPTY_MESSAGE();

					sndMsg->setContentAndTypeId(answer);

					PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)sndMsg, 0);
				}

				if (response.basicInfo.status &
					FileOperationResponse::FileOperationResponseStatus::FORS_Rewrite)
				{
					filename = response.destnationFileName;

					CString msgBoxText = L"Rewrite";
					msgBoxText += (_T(" ") + filename + _T("?")).c_str();
					int ret = this->MessageBox(msgBoxText, _T("Notice:"), MB_YESNO);

					OperationAnswer answer = {};
					answer.operationAnswer =
						(ret == IDYES) ? OperationAnswer::OA_Retry : OperationAnswer::OA_Skip;
					Message* sndMsg = CREATE_EMPTY_MESSAGE();

					sndMsg->setContentAndTypeId(answer);

					PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)sndMsg, 0);
				}
			}

			break;
		}
		case Message::MessageTypeIds::MT_OperationAnswerType:
		{
			OperationAnswer* pAnswer = (OperationAnswer*)msg->getContentPtr();
			switch (pAnswer->operationAnswer)
			{
			case OperationAnswer::OA_Success:
			{
				std::wstring statusText = *itor + L" is " + GetOperationString();
				status.SetWindowText(statusText.c_str());
				++itor;
				if (itor == pFileList->end())
				{
					finished = true;

					CString msgBoxText = GetOperationString();
					msgBoxText += _T(" operation done!");

					this->MessageBox(msgBoxText, _T("Notice:"), MB_OK);
					EndDialog(0);
				}
				else
				{
					FileOperationRequest request;
					request.src = *itor;
					request.dest = destPath;
					request.verb.flags = FileOperationRequest::FileOperationFlags::FOF_ShowProgess;
					request.verb.operation = GetOperationCode();

					Message* sndMsg = CREATE_EMPTY_MESSAGE();
					sndMsg->setContentAndTypeId(request);
					PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)sndMsg, 0);
				}
				break;
			}
			case OperationAnswer::OA_Failed:
			{
				finished = true;
				if (!canceled)
				{
					CString msgBoxText = GetOperationString();
					msgBoxText += (*itor + _T(" failed")).c_str();

					this->MessageBox(msgBoxText, _T("Error:"), MB_OK);
					EndDialog(0);
				}
				break;
			}
			default:
				break;
			}
		}
		default:
			break;
		}

		DESTROY_MESSAGE(msg);
	}

	return 0;
}


BOOL CRemoteOperationDialog::OnInitDialog()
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
		if (!font.CreateFontW(16
			, 0, 0, 0, 0, 0, 0, 0, GB2312_CHARSET, 0, 0, 0, 0, _T("宋体")))
			break;
		status.SetFont(&font);

		iStep = 1;

		//创建专用的线程用于网络IO，使用Windows消息机制通讯
		hNetworkThread = CreateNetworkThread(GetSafeHwnd());
		if (hNetworkThread == INVALID_HANDLE_VALUE)
			break;
		CString msgBoxText = GetOperationString();
		msgBoxText += " files";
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

	//return TRUE;  // return TRUE unless you set the focus to a control
	// 异常: OCX 属性页应返回 FALSE
}

void CRemoteOperationDialog::OnBnClickedCancelprogeess()
{
	OperationAnswer answer = {};
	answer.operationAnswer = OperationAnswer::OA_Cancel;
	Message* sndMsg = CREATE_EMPTY_MESSAGE();

	sndMsg->setContentAndTypeId(answer);
	canceled = true;

	PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)sndMsg, 0);
	// TODO: 在此添加控件通知处理程序代码
	EndDialog(0);
}

void CRemoteOperationDialog::OnGetMinMaxInfo(MINMAXINFO* lpMMI)
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值

	lpMMI->ptMinTrackSize.x = 350;
	lpMMI->ptMinTrackSize.y = 150;

	//CDialogEx::OnGetMinMaxInfo(lpMMI);
}
