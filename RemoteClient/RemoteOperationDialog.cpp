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
	  noticeWnd(NULL)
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
END_MESSAGE_MAP()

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
		request.dest = *itor;
		request.verb.flags = FileOperationRequest::FileOperationFlags::FOF_ShowProgess;
		request.verb.operation = FileOperationRequest::FileOperations::FO_Delete;

		Message* msg = CREATE_EMPTY_MESSAGE();
		msg->setContentAndTypeId(Message::MessageTypeIds::MT_FileOperationRequestType, request);

		std::wstring statusText = L"Start delete " + *itor;
		status.SetWindowText(statusText.c_str());

		PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)msg, 0);

		break;
	}
	case THREAD_READY_SOCKET_FAILED:
	{
		if (!finished)
		{
			//socket报错
			MessageBox(_T("Socket operation error!"), _T("Operation Error:"), MB_OK);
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

			if (response.basicInfo.status &
				FileOperationResponse::FileOperationResponseStatus::FORS_Ok)
			{
				std::wstring statusText = response.fileName + L" is Deleted";
				status.SetWindowText(statusText.c_str());
			}

			if (response.basicInfo.status &
				FileOperationResponse::FileOperationResponseStatus::FORS_CanRetry)
			{
				std::wstring msgBoxText = L"Delete " + response.fileName
					+ L" failed, retry?";
				int ret = MessageBox(msgBoxText.c_str(), _T("Error:"), MB_YESNO);

				OperationAnswer answer = {};
				answer.operationAnswer =
					(ret == IDYES) ? OperationAnswer::OA_Retry : OperationAnswer::OA_Skip;
				Message* sndMsg = CREATE_EMPTY_MESSAGE();

				sndMsg->setContentAndTypeId(Message::MessageTypeIds::MT_OperationAnswerType,
					sizeof answer, &answer);

				PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)sndMsg, 0);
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
				std::wstring statusText = *itor + L" is delete";
				status.SetWindowText(statusText.c_str());
				++itor;
				if (itor == pFileList->end())
				{
					finished = true;
					MessageBox(_T("Delete operation done!"), _T("Notice:"), MB_OK);
					EndDialog(0);
				}
				else
				{
					FileOperationRequest request;
					request.dest = *itor;
					request.verb.flags = FileOperationRequest::FileOperationFlags::FOF_ShowProgess;
					request.verb.operation = FileOperationRequest::FileOperations::FO_Delete;

					Message* sndMsg = CREATE_EMPTY_MESSAGE();
					sndMsg->setContentAndTypeId(Message::MessageTypeIds::MT_FileOperationRequestType, request);
					PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)sndMsg, 0);
				}
				break;
			}
			case OperationAnswer::OA_Failed:
			{
				std::wstring msgBoxText = L"Delete " + *itor
					+ L" failed";
				finished = true;
				MessageBox(msgBoxText.c_str(), _T("Error:"), MB_OK);
				EndDialog(0);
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

	// TODO:  在此添加额外的初始化
	
	int iStep = 0;
	do
	{
		RECT statusRect;
		status.GetWindowRect(&statusRect);
		//字体初始化
		if (!font.CreateFontW(statusRect.bottom - statusRect.top - 8
			, 0, 0, 0, 0, 0, 0, 0, GB2312_CHARSET, 0, 0, 0, 0, _T("宋体")))
			break;
		status.SetFont(&font);

		iStep = 1;

		//创建专用的线程用于网络IO，使用Windows消息机制通讯
		hNetworkThread = CreateNetworkThread(GetSafeHwnd());
		if (hNetworkThread == INVALID_HANDLE_VALUE)
			break;

		SetWindowText(_T("Delete files"));

		return TRUE;

	} while (false);

	switch (iStep)
	{
	case 0:
		::MessageBox(NULL, _T("Font initiailization failed!"), _T("Error:"), MB_OK);
		break;
	case 1:
		::MessageBox(NULL, _T("Network thread initialization failed!"), _T("Error:"), MB_OK);
		break;
	}

	EndDialog(0);
	return FALSE;

	//return TRUE;  // return TRUE unless you set the focus to a control
	// 异常: OCX 属性页应返回 FALSE
}
