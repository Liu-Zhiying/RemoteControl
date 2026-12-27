// FileTransDlg.cpp: 实现文件
//

#include "RemoteClient.h"
#include "afxdialogex.h"
#include "FileTransDialog.h"
#include "NetworkThreadEntry.h"
#include "ClientExt.h"
#include "Server Files/WinInfo.h"
#include "RemoteOperationDialogThread.h"
#include "FileNetTransOperationThread.h"
#include "SetNameDialog.h"
#include "Server Files/Utils.h"
#include <process.h>
#include <stdio.h>
#include <algorithm>

#if !defined(UNICODE) && defined(_UNICODE)
#error Code must compile in Unicode environment.
#endif

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

#define NAME_COLUMN_INDEX 0
#define DATE_COLUMN_INDEX 1
#define TYPE_COLUMN_INDEX 2
#define SIZE_COLUMN_INDEX 3

// CFileTransDlg 对话框

IMPLEMENT_DYNAMIC(CFileTransDialog, CDialogEx)

CFileTransDialog::CFileTransDialog(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_FILETRANS_DIALOG, pParent),
	fileOperationController(*this)
{}


CFileTransDialog::~CFileTransDialog()
{}


void CFileTransDialog::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_PATH, pathCtrl);
	DDX_Control(pDX, IDC_STATUS, statusText);
	DDX_Control(pDX, IDC_VIEW, viewCtrl);
	DDX_Control(pDX, IDC_BACK, backCtrl);
	DDX_Control(pDX, IDC_FLUSHBTN, flushCtrl);
}


BEGIN_MESSAGE_MAP(CFileTransDialog, CDialogEx)
	ON_MESSAGE(WM_THREADNOTIFY, OnThreadReady)
	ON_MESSAGE(WM_RECVMSG, OnMessageRecv)
	ON_MESSAGE(WM_FLUSH, OnFlush)
	ON_NOTIFY(NM_DBLCLK, IDC_VIEW, &CFileTransDialog::OnNMDblclkView)
	ON_BN_CLICKED(IDC_BACK, &CFileTransDialog::OnBnClickedBack)
	ON_NOTIFY(NM_RCLICK, IDC_VIEW, &CFileTransDialog::OnNMRClickView)
	ON_WM_DESTROY()
	ON_COMMAND(ID_FILE_DELETE, &CFileTransDialog::OnFileDelete)
	ON_BN_CLICKED(IDC_FLUSHBTN, &CFileTransDialog::OnBnClickedFlushBtn)
	ON_COMMAND(ID_FILE_COPY, &CFileTransDialog::OnFileCopy)
	ON_COMMAND(ID_FILE_CUT, &CFileTransDialog::OnFileCut)
	ON_COMMAND(ID_FILE_PASTE, &CFileTransDialog::OnFilePaste)
	ON_COMMAND(ID_FILE_RENAME, &CFileTransDialog::OnFileRename)
	ON_COMMAND(ID_FILE_DOWNLOAD, &CFileTransDialog::OnFileDownload)
	ON_COMMAND(ID_FILE_UPLOAD, &CFileTransDialog::OnFileUpload)
	ON_COMMAND(ID_FILE_CREATEFOLDER, &CFileTransDialog::OnFileCreatefolder)
END_MESSAGE_MAP()

LRESULT CFileTransDialog::CFileOperationController::OnThreadReady(WPARAM wParam, LPARAM lParam)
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
		//开启控件
		TCHAR szBuffer[40] = {};
		//更新ip
		_stprintf_s(szBuffer, _T("%u.%u.%u.%u:%u"),
			((ServerInfo::ipAddress >> 24) & 0xff),
			((ServerInfo::ipAddress >> 16) & 0xff),
			((ServerInfo::ipAddress >> 8) & 0xff),
			(ServerInfo::ipAddress & 0xff),
			ServerInfo::port);
		//设置server控件
		dlg.GetDlgItem(IDC_SERVER)->EnableWindow(true);
		dlg.GetDlgItem(IDC_SERVER)->SetWindowText(szBuffer);

		break;
	}
	case THREAD_READY_SOCKET_FAILED:
	{
		//socket报错
		dlg.statusText.SetWindowText(_T("Socket operation failed!"));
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


LRESULT CFileTransDialog::CFileOperationController::OnMessageRecv(WPARAM wParam, LPARAM lParam)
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

		//如果是create folder操作，显示操作结果
		if (GetOperation() == CFileTransDialog::CFileOperationController::Operations::CreateFolder)
		{
			if (pMessage->getTypeId() == Message::MT_OperationAnswerType)
			{
				OperationAnswer answer = *(OperationAnswer*)pMessage->getContentPtr();

				CString messageContent = _T("Create folder ");

				messageContent += GetOperationFileList().begin()->c_str();
				messageContent += answer.operationAnswer == OperationAnswer::OA_Success ? "successfully" : "failed";

				dlg.MessageBox(messageContent, _T("Notice"), MB_OK);

				dlg.statusText.SetWindowText(messageContent);
			}

			SetOperation(CFileTransDialog::CFileOperationController::Operations::NoOperation);
			SetOperationFileList(std::list<std::wstring>());

			dlg.PostMessage(WM_FLUSH, 0, 0);
		}
		//如果是rename操作，显示操作结果
		else if (GetOperation() == CFileTransDialog::CFileOperationController::Operations::Rename)
		{
			if (pMessage->getTypeId() == Message::MT_OperationAnswerType)
			{
				OperationAnswer answer = *(OperationAnswer*)pMessage->getContentPtr();

				CString messageContent = _T("Rename file ");

				messageContent += GetOperationFileList().begin()->c_str();
				messageContent += L" to ";
				messageContent += (++GetOperationFileList().begin())->c_str();
				messageContent += L" ";
				messageContent += answer.operationAnswer == OperationAnswer::OA_Success ? "successfully" : "failed";

				dlg.MessageBox(messageContent, _T("Notice"), MB_OK);

				dlg.statusText.SetWindowText(messageContent);
			}

			SetOperation(CFileTransDialog::CFileOperationController::Operations::NoOperation);
			SetOperationFileList(std::list<std::wstring>());

			dlg.PostMessage(WM_FLUSH, 0, 0);
		}
		//如果在更新数据，消息包传递給数据更新函数
		else if (IsUpdating())
		{
			EndUpdateFileList(pMessage);
		}
		else if (pMessage->getTypeId() == Message::MessageTypeIds::MT_WinKernelInfoType)
		{
			WinKernelInfo* pRemoteKernelInfo = (WinKernelInfo*)pMessage->getContentPtr();
			flags_t thisMachineArch;
			GetWinKernelInfo(NULL, NULL, &thisMachineArch);
			if (pRemoteKernelInfo->arch != thisMachineArch)
			{
				dlg.EndDialog(0);
			}
			else
			{
				//开始从根目录更新数据
				BeginUpdateFileList(_T(""), true);
			}
		}
		DESTROY_MESSAGE(pMessage);
	}
	return 0;
}

LRESULT CFileTransDialog::OnThreadReady(WPARAM wParam, LPARAM lParam)
{
	return fileOperationController.OnThreadReady(wParam, lParam);
}

LRESULT CFileTransDialog::OnMessageRecv(WPARAM wParam, LPARAM lParam)
{
	return fileOperationController.OnMessageRecv(wParam, lParam);
}

LRESULT CFileTransDialog::OnFlush(WPARAM wParam, LPARAM lParam)
{
	fileOperationController.BeginUpdateFileList(fileOperationController.GetCurrentPath(), true);
	return 0;
}


void CFileTransDialog::OnNMDblclkView(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMITEMACTIVATE pNMItemActivate = reinterpret_cast<LPNMITEMACTIVATE>(pNMHDR);
	if (pNMItemActivate->iItem < 0)
		return;
	//是目录才更新数据
	if (viewCtrl.GetItemData(pNMItemActivate->iItem) & FILE_ATTRIBUTE_DIRECTORY)
	{
		//拼接子目录字符串
		CString newPath = fileOperationController.GetCurrentPath();
		if (newPath.GetLength())
			newPath += _T("\\");
		newPath += viewCtrl.GetItemText(pNMItemActivate->iItem, 0);
		//开始更新数据
		fileOperationController.BeginUpdateFileList(newPath, true);
	}
	*pResult = 0;
}


void CFileTransDialog::OnBnClickedBack()
{
	CString newPath = fileOperationController.GetCurrentPath();
	RPathReader pathReader(newPath);
	size_t begIndex, endIndex;
	//获取父目录字符串
	pathReader.GetNextDirectoryName(begIndex, endIndex);
	newPath.Delete((int)begIndex, (int)(endIndex - begIndex));
	//开始更新数据
	fileOperationController.BeginUpdateFileList(newPath, true);
}


BOOL CFileTransDialog::PreTranslateMessage(MSG* pMsg)
{
	//回车读取路径
	if (pMsg->message == WM_KEYDOWN && pMsg->wParam == VK_RETURN)
	{
		CString newPath;
		pathCtrl.GetWindowText(newPath);
		fileOperationController.BeginUpdateFileList(newPath, false);
		return TRUE;
	}
	return CDialogEx::PreTranslateMessage(pMsg);
}


void CFileTransDialog::CFileOperationController::BeginUpdateFileList(CString newPath, bool isListDir)
{
	dlg.viewCtrl.EnableWindow(false);
	dlg.pathCtrl.EnableWindow(false);
	dlg.backCtrl.EnableWindow(false);
	dlg.flushCtrl.EnableWindow(false);

	updating = true;
	this->isListDir = isListDir;

	FileOperationRequest request;

#if defined(UNICODE) || defined(_UNICODE)
	request.dest = newPath;
#else
	request.dest = MultiByteToWide(newPath.GetString());
#endif
	this->newPath = newPath;
	if (isListDir && newPath[0] != 0)
	{
		if(newPath[newPath.GetLength() - 1] == L'\\')
			request.dest += L"*";
		else
			request.dest += L"\\*";
	}
	//更新状态
#if defined(UNICODE) || defined(_UNICODE)
	dlg.statusText.SetWindowText((_T("List ") + request.dest).c_str());
#else
	dlg.statusText.SetWindowText((_T("List ") + WideToMultiByte(request.dest)).c_str());
#endif
	

	request.verb.operation = FileOperationRequest::FileOperations::FO_List;

	Message* sendMsg = CREATE_EMPTY_MESSAGE();
	sendMsg->setContentAndTypeId(request);

	MessageSend(sendMsg);
}


void CFileTransDialog::CFileOperationController::EndUpdateFileList(Message* pMsg)
{
	switch (pMsg->getTypeId())
	{
	case Message::MT_FileListResultType:
	{

		//获取结果
		FileListResult result;
		result.parseFromRawData(pMsg->getContentPtr(), pMsg->getContentByteLen());

		if (!isListDir)
		{
			FileOperationRequest request;
			request.verb.operation = FileOperationRequest::FileOperations::FO_List;
			isListDir = true;
			auto itor = result.infos.cbegin();
			if (itor != result.infos.cend() && itor->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			{
#if defined(UNICODE) || defined(_UNICODE)
				request.dest = newPath + L"\\*";
#else
				request.dest = MultiByteToWide(newPath.GetString()) + L"\\*";
#endif
			}
			else
			{
				size_t begIndex, endIndex;
				RPathReader pathReader(newPath);
				pathReader.GetNextDirectoryName(begIndex, endIndex);

				newPath.Delete((int)begIndex, (int)(endIndex - begIndex));

#if defined(UNICODE) || defined(_UNICODE)
				request.dest = newPath + L"\\*";
#else
				request.dest = MultiByteToWide(newPath.GetString()) + L"\\*";
#endif
			}

			Message* sendMsg = CREATE_EMPTY_MESSAGE();
			sendMsg->setContentAndTypeId(request);

			MessageSend(sendMsg);
			break;
		}
		else
		{

			//更新控件 Begin

			curPath = newPath;

			int iLength = curPath.GetLength();

			if (iLength && curPath[iLength - 1] == L'\\')
				curPath.Delete(iLength - 1);

			dlg.pathCtrl.SetWindowText(curPath);

			dlg.viewCtrl.DeleteAllItems();

			int imageIndex = !dlg.pathCtrl.GetWindowTextLength() ? 2 : 0;
			int count = 0;

			for (auto beg = result.infos.cbegin(); beg != result.infos.cend(); ++beg)
			{
				if (imageIndex < 2)
					imageIndex = beg->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? 1 : 0;

#if defined(UNICODE) || defined(_UNICODE)
				dlg.viewCtrl.InsertItem(LVIF_TEXT | LVIF_IMAGE | LVIF_PARAM,
					count, beg->cFileName, 0, 0, imageIndex,
					beg->dwFileAttributes);
#else
				dlg.viewCtrl.InsertItem(LVIF_TEXT | LVIF_IMAGE | LVIF_PARAM,
					count, WideToMultiByte(beg->cFileName).c_str(), 0, 0, imageIndex,
					beg->dwFileAttributes);
#endif
				

				CString temp;
				FORMAT_DATETIME_TO_CSTR(beg->lastWriteTime, temp);

				if (curPath.GetLength())
				{
					dlg.viewCtrl.SetItemText(count, DATE_COLUMN_INDEX, temp);

					if (beg->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
					{
						dlg.viewCtrl.SetItemText(count, TYPE_COLUMN_INDEX, _T("Directory"));
					}
					else
					{
						UINT64 size = ((UINT64)beg->nFileSizeHigh << 32) + beg->nFileSizeLow;
						size = size / 1024 + ((size % 1024) ? 1 : 0);
						temp.Format(_T("%llu kb"), size);
						dlg.viewCtrl.SetItemText(count, TYPE_COLUMN_INDEX, _T("File"));
						dlg.viewCtrl.SetItemText(count, SIZE_COLUMN_INDEX, temp);
					}
				}
				else
				{
					dlg.viewCtrl.SetItemText(count, TYPE_COLUMN_INDEX, _T("Drive"));
				}

				++count;
			}

			//更新控件 End

			dlg.viewCtrl.EnableWindow(true);
			dlg.pathCtrl.EnableWindow(true);
			dlg.backCtrl.EnableWindow(true);
			dlg.flushCtrl.EnableWindow(true);

			updating = false;

			dlg.statusText.SetWindowText(_T("Operation finished!"));
		}
		
		break;
	}
	case Message::MT_OperationAnswerType:
	{
		dlg.MessageBox(_T("List file failed"), _T("Error"), MB_OK);

		dlg.statusText.SetWindowText(_T("Operation failed!"));

		dlg.viewCtrl.EnableWindow(true);
		dlg.pathCtrl.EnableWindow(true);
		dlg.backCtrl.EnableWindow(true);
		dlg.flushCtrl.EnableWindow(true);
		
		break;
	}
	default:
	{
		break;
	}
	}
}


void CFileTransDialog::OnNMRClickView(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMITEMACTIVATE pNMItemActivate = reinterpret_cast<LPNMITEMACTIVATE>(pNMHDR);
	// TODO: 在此添加控件通知处理程序代码

	CPoint mousePoint;
	GetCursorPos(&mousePoint);

	CMenu* pShowMenu = menu.GetSubMenu(0);

	if (!fileOperationController.CanSetOperation())
	{
		menu.EnableMenuItem(ID_FILE_COPY, MF_GRAYED);
		menu.EnableMenuItem(ID_FILE_CUT, MF_GRAYED);
		menu.EnableMenuItem(ID_FILE_DELETE, MF_GRAYED);
	}
	else
	{
		menu.EnableMenuItem(ID_FILE_COPY, MF_ENABLED);
		menu.EnableMenuItem(ID_FILE_CUT, MF_ENABLED);
		menu.EnableMenuItem(ID_FILE_DELETE, MF_ENABLED);
	}

	if (!fileOperationController.CanDoOperation())
		pShowMenu->EnableMenuItem(ID_FILE_PASTE, MF_GRAYED);
	else
		pShowMenu->EnableMenuItem(ID_FILE_PASTE, MF_ENABLED);

	pShowMenu->TrackPopupMenu(TPM_RIGHTBUTTON, mousePoint.x, mousePoint.y, this);

	*pResult = 0;
}


bool CFileTransDialog::CFileOperationController::DoOperation()
{
	return false;
}


BOOL CFileTransDialog::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	// TODO:  在此添加额外的初始化
	HMODULE hShell32 = NULL;
	int iStep = 0;

	do
	{
		//创建专用的线程用于网络IO，使用Windows消息机制通讯
		if (!fileOperationController.InitNetworkThread())
			break;

		iStep = 1;

		//设置目录控件的列
		//名字
		if (viewCtrl.InsertColumn(NAME_COLUMN_INDEX, _T("Name"), LVCFMT_LEFT, 180) == -1)
			break;
		//修改时间
		if (viewCtrl.InsertColumn(DATE_COLUMN_INDEX, _T("Midify Date"), LVCFMT_LEFT, 180) == -1)
			break;
		//类型
		if (viewCtrl.InsertColumn(TYPE_COLUMN_INDEX, _T("Type"), LVCFMT_LEFT, 180) == -1)
			break;
		//大小
		if (viewCtrl.InsertColumn(SIZE_COLUMN_INDEX, _T("Size"), LVCFMT_LEFT, 180) == -1)
			break;
		//加载菜单
		if (!menu.LoadMenu(MAKEINTRESOURCE(IDR_FILEOPTMENU)))
			break;

		iStep = 2;

		//加载shell32动态库，加载些图标
		hShell32 = LoadLibraryW(L"shell32.dll");
		if (hShell32 == NULL)
			break;

		iStep = 3;

		if (!SetTimer(0, 5000, NULL))
			break;

		iStep = 4;

		//创建图像列表
		if (!viewImageList.Create(32, 32, ILC_COLOR32, 3, 1))
			break;
		//文件图标
		if (viewImageList.Add(LoadIcon(hShell32, MAKEINTRESOURCE(1))) == -1)
			break;
		//文件夹图标
		if (viewImageList.Add(LoadIcon(hShell32, MAKEINTRESOURCE(4))) == -1)
			break;
		//磁盘图标
		if (viewImageList.Add(LoadIcon(hShell32, MAKEINTRESOURCE(9))) == -1)
			break;
		//设置列表
		viewCtrl.SetImageList(&viewImageList, LVSIL_SMALL);
		
		return TRUE;

	} while (false);

	switch (iStep)
	{
	case 0:
		this->MessageBox(_T("Network thread create failed\n"), _T("Error:"), MB_OK);
		break;
	case 1:
		this->MessageBox(_T("File list control row initialization\n"), _T("Error:"), MB_OK);
		break;
	case 2:
		this->MessageBox(_T("Shell32.dll load failed\n"), _T("Error:"), MB_OK);
		break;
	case 3:
		this->MessageBox(_T("Timer initialization failed\n"), _T("Error:"), MB_OK);
		break;
	case 4:
		this->MessageBox(_T("File list control image initialization\n"), _T("Error:"), MB_OK);
		break;
	default:
		break;
	}

	//释放动态库
	if (hShell32 != NULL)
		FreeLibrary(hShell32);

	EndDialog(0);

	return FALSE;
	//return TRUE;  // return TRUE unless you set the focus to a control
	// 异常: OCX 属性页应返回 FALSE
}


void CFileTransDialog::OnDestroy()
{
	// TODO: 在此添加消息处理程序代码和/或调用默认值

	//退出线程
	fileOperationController.DeInitNetworkThread();
	menu.DestroyMenu();
	viewImageList.DeleteImageList();
	CDialogEx::OnDestroy();
}


void CFileTransDialog::OnFileDelete()
{
	// TODO: 在此添加命令处理程序代码
#if defined(UNICODE) || defined(_UNICODE)
	std::wstring pathRoot = fileOperationController.GetCurrentPath();
#else
	std::wstring pathRoot = MultiByteToWide(fileOperationController.GetCurrentPath());
#endif
	
	std::list<std::wstring>* targetFiles = CREATE_TARGET_FILE_LIST();

	POSITION pos = viewCtrl.GetFirstSelectedItemPosition();
	while (pos != NULL)
	{
		int itemIndex = viewCtrl.GetNextSelectedItem(pos);

#if defined(UNICODE) || defined (_UNICODE)
		std::wstring pathSub = viewCtrl.GetItemText(itemIndex, NAME_COLUMN_INDEX);
#else
		std::wstring pathSub = MultiByteToWide(viewCtrl.GetItemText(itemIndex, NAME_COLUMN_INDEX).GetString());
#endif
		
		targetFiles->push_back(pathRoot + L'\\' + pathSub);
	}

	CRemoteOperationDialogThread* pNewThread = new CRemoteOperationDialogThread;

	pNewThread->dialog.pFileList = targetFiles;
	pNewThread->m_bAutoDelete = TRUE;
	pNewThread->dialog.operation = CFileTransDialog::CFileOperationController::Operations::Delete;
	pNewThread->dialog.noticeWnd = *this;

	if (!pNewThread->CreateThread())
	{
		this->MessageBox(_T("Progress thread for operation creating failed\n"), _T("Error"), MB_OK);
		delete pNewThread;
	}
}


void CFileTransDialog::OnBnClickedFlushBtn()
{
	// TODO: 在此添加控件通知处理程序代码
	fileOperationController.BeginUpdateFileList(fileOperationController.GetCurrentPath(), true);
}

void CFileTransDialog::OnFileCopy()
{
	// TODO: 在此添加命令处理程序代码

	//获取要复制的文件路径
#if defined(UNICODE) || defined(_UNICODE)
	std::wstring pathRoot = fileOperationController.GetCurrentPath();
#else
	std::wstring pathRoot = MultiByteToWide(fileOperationController.GetCurrentPath());
#endif

	std::list<std::wstring>* targetFiles = CREATE_TARGET_FILE_LIST();

	POSITION pos = viewCtrl.GetFirstSelectedItemPosition();
	while (pos != NULL)
	{
		int itemIndex = viewCtrl.GetNextSelectedItem(pos);
#if defined(UNICODE) || defined (_UNICODE)
		std::wstring pathSub = viewCtrl.GetItemText(itemIndex, NAME_COLUMN_INDEX);
#else
		std::wstring pathSub = MultiByteToWide(viewCtrl.GetItemText(itemIndex, NAME_COLUMN_INDEX).GetString());
#endif
		targetFiles->push_back(pathRoot + L'\\' + pathSub);
	}

	fileOperationController.SetOperationFileList(*targetFiles);
	DESTROY_TARGET_FILE_LIST(targetFiles);
	if (fileOperationController.CanSetOperation())
		fileOperationController.SetOperation(CFileTransDialog::CFileOperationController::Operations::Copy);

#if defined(UNICODE) || defined(_UNICODE)
	fileOperationController.SetOperationRoot(pathRoot.c_str());
#else
	fileOperationController.SetOperationRoot(WideToMultiByte(pathRoot).c_str());
#endif
	
}

void CFileTransDialog::OnFileCut()
{
	// TODO: 在此添加命令处理程序代码

	//获取要剪切的文件路径
#if defined(UNICODE) || defined(_UNICODE)
	std::wstring pathRoot = fileOperationController.GetCurrentPath();
#else
	std::wstring pathRoot = MultiByteToWide(fileOperationController.GetCurrentPath());
#endif

	std::list<std::wstring>* targetFiles = CREATE_TARGET_FILE_LIST();

	POSITION pos = viewCtrl.GetFirstSelectedItemPosition();
	while (pos != NULL)
	{
		int itemIndex = viewCtrl.GetNextSelectedItem(pos);

#if defined(UNICODE) || defined (_UNICODE)
		std::wstring pathSub = viewCtrl.GetItemText(itemIndex, NAME_COLUMN_INDEX);
#else
		std::wstring pathSub = MultiByteToWide(viewCtrl.GetItemText(itemIndex, NAME_COLUMN_INDEX).GetString());
#endif
		targetFiles->push_back(pathRoot + L'\\' + pathSub);
	}

	fileOperationController.SetOperationFileList(*targetFiles);
	DESTROY_TARGET_FILE_LIST(targetFiles);
	if (fileOperationController.CanSetOperation())
		fileOperationController.SetOperation(CFileTransDialog::CFileOperationController::Operations::Cut);

#if defined(UNICODE) || defined(_UNICODE)
	fileOperationController.SetOperationRoot(pathRoot.c_str());
#else
	fileOperationController.SetOperationRoot(WideToMultiByte(pathRoot).c_str());
#endif
}

void CFileTransDialog::OnFilePaste()
{
	// TODO: 在此添加命令处理程序代码


#if defined(UNICODE) || defined (_UNICODE)
	std::wstring pathRoot = fileOperationController.GetCurrentPath();

	if (pathRoot == fileOperationController.GetOperationRoot())
	{
		this->MessageBox(_T("Can not copy/cut in same root directory."), _T("Error"), MB_OK);
		return;
	}
#else
	std::wstring pathRoot = MultiByteToWide(fileOperationController.GetCurrentPath());

	if (pathRoot == MultiByteToWide(fileOperationController.GetOperationRoot()))
	{
		this->MessageBox(_T("Can not copy/cut in same root directory."), _T("Error"), MB_OK);
		return;
	}
#endif

	

	CRemoteOperationDialogThread* pNewThread = new CRemoteOperationDialogThread;

	std::list<std::wstring>* pFileList = CREATE_TARGET_FILE_LIST();

	*pFileList = fileOperationController.GetOperationFileList();

	pNewThread->dialog.pFileList = pFileList;
	pNewThread->m_bAutoDelete = TRUE;
	pNewThread->dialog.noticeWnd = *this;
	pNewThread->dialog.operation = fileOperationController.GetOperation();
	pNewThread->dialog.destPath = pathRoot;

	if (fileOperationController.GetOperation() == CFileTransDialog::CFileOperationController::Operations::Cut)
	{
		fileOperationController.SetOperation(CFileTransDialog::CFileOperationController::NoOperation);
		fileOperationController.SetOperationRoot(NULL);
		fileOperationController.SetOperationFileList({});
	}

	if (!pNewThread->CreateThread())
	{
		this->MessageBox(_T("Progress thread for operation creating failed\n"), _T("Error"), MB_OK);
		delete pNewThread;
	}
}

void CFileTransDialog::OnFileRename()
{
	// TODO: 在此添加命令处理程序代码
#if defined(UNICODE) || defined(_UNICODE)
	std::wstring pathRoot = fileOperationController.GetCurrentPath();
#else
	std::wstring pathRoot = MultiByteToWide(fileOperationController.GetCurrentPath());
#endif

	POSITION pos = viewCtrl.GetFirstSelectedItemPosition();
	int itemIndex = viewCtrl.GetNextSelectedItem(pos);

#if defined(UNICODE) || defined (_UNICODE)
	std::wstring oldName = viewCtrl.GetItemText(itemIndex, NAME_COLUMN_INDEX);
#else
	std::wstring oldName = MultiByteToWide(viewCtrl.GetItemText(itemIndex, NAME_COLUMN_INDEX).GetString());
#endif

	if (pos != NULL)
	{
		this->MessageBox(_T("Please select one file to rename."), _T("Error"), MB_OK);
		return;
	}

	CSetNameDialog setNameDlg;

	setNameDlg.name = oldName.c_str();
	if (setNameDlg.DoModal() != IDOK)
		return;

#if defined(UNICODE) || defined(_UNICODE)
	std::wstring newName = setNameDlg.name.GetString();
#else
	std::wstring newName = MultiByteToWide(setNameDlg.name.GetString());
#endif
	

	Message* sndMsg = CREATE_EMPTY_MESSAGE();
	FileOperationRequest request;
	request.verb.operation = FileOperationRequest::FileOperations::FO_Rename;
	request.src = pathRoot + L'\\' + oldName;
	request.dest = pathRoot + L'\\' + newName;
	
	sndMsg->setContentAndTypeId(request);

	fileOperationController.MessageSend(sndMsg);

	fileOperationController.SetOperationFileList({ request.src, request.dest });

	fileOperationController.SetOperation(CFileTransDialog::CFileOperationController::Operations::Rename);
}

void CFileTransDialog::OnFileDownload()
{
	// TODO: 在此添加命令处理程序代码
	CString localPathRoot;

#if defined(UNICODE) || defined (_UNICODE)
	std::wstring pathRoot = fileOperationController.GetCurrentPath();
#else
	std::wstring pathRoot = MultiByteToWide(fileOperationController.GetCurrentPath());
#endif

	std::list<std::wstring> remoteItems;

	POSITION pos = viewCtrl.GetFirstSelectedItemPosition();
	while (pos != NULL)
	{
		int itemIndex = viewCtrl.GetNextSelectedItem(pos);

#if defined(UNICODE) || defined (_UNICODE)
		std::wstring pathSub = viewCtrl.GetItemText(itemIndex, NAME_COLUMN_INDEX);
#else
		std::wstring pathSub = MultiByteToWide(viewCtrl.GetItemText(itemIndex, NAME_COLUMN_INDEX).GetString());
#endif

		remoteItems.push_back(pathRoot + L'\\' + pathSub);
	}

	if (remoteItems.size() != 1)
	{
		MessageBox(_T("Please signle select items."), _T("Notice:"), MB_OK);
		return;
	}

	CFolderPickerDialog dlg(NULL, OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST, this);

	// 可选：设置对话框标题
	dlg.m_ofn.lpstrTitle = _T("请选择目标文件夹");

	if (dlg.DoModal() == IDOK)
		localPathRoot = dlg.GetPathName(); // 获取完整文件夹路径
	else
		return;

	CFileNetTransOperationThread* pNewThread = new CFileNetTransOperationThread;

	std::list<std::wstring>* pFileList = CREATE_TARGET_FILE_LIST();

	*pFileList = fileOperationController.GetOperationFileList();

	pNewThread->m_bAutoDelete = TRUE;
	pNewThread->dialog.noticeWnd = *this;
	pNewThread->dialog.isSend = false;
	pNewThread->dialog.remotePathRoot = *remoteItems.begin();
#if defined(UNICODE) || defined(_UNICODE)
	pNewThread->dialog.pathRoot = localPathRoot;
#else
	pNewThread->dialog.pathRoot = MultiByteToWide(localPathRoot.GetString());
#endif
	

	if (!pNewThread->CreateThread())
	{
		this->MessageBox(_T("Progress thread for operation creating failed\n"), _T("Error"), MB_OK);
		delete pNewThread;
	}
}

void CFileTransDialog::OnFileUpload()
{
	// TODO: 在此添加命令处理程序代码
	CString localPathRoot;

	CFolderPickerDialog dlg(NULL, OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST, this);

	// 可选：设置对话框标题
	dlg.m_ofn.lpstrTitle = _T("请选择目标文件夹");

	if (dlg.DoModal() == IDOK)
		localPathRoot = dlg.GetPathName(); // 获取完整文件夹路径
	else
		return;

#if defined(UNICODE) || defined (_UNICODE)
	std::wstring pathRoot = fileOperationController.GetCurrentPath();
#else
	std::wstring pathRoot = MultiByteToWide(fileOperationController.GetCurrentPath());
#endif

	CFileNetTransOperationThread* pNewThread = new CFileNetTransOperationThread;

	std::list<std::wstring>* pFileList = CREATE_TARGET_FILE_LIST();

	*pFileList = fileOperationController.GetOperationFileList();

	pNewThread->m_bAutoDelete = TRUE;
	pNewThread->dialog.noticeWnd = *this;
	pNewThread->dialog.isSend = true;
	pNewThread->dialog.remotePathRoot = pathRoot.c_str();
#if defined(UNICODE) || defined(_UNICODE)
	pNewThread->dialog.pathRoot = localPathRoot;
#else
	pNewThread->dialog.pathRoot = MultiByteToWide(localPathRoot.GetString());
#endif

	if (!pNewThread->CreateThread())
	{
		this->MessageBox(_T("Progress thread for operation creating failed\n"), _T("Error"), MB_OK);
		delete pNewThread;
	}
}

void CFileTransDialog::OnFileCreatefolder()
{
	// TODO: 在此添加命令处理程序代码
	CSetNameDialog setNameDlg;

	if (setNameDlg.DoModal() != IDOK)
		return;

#if defined(UNICODE) || defined(_UNICODE)
	std::wstring pathRoot = fileOperationController.GetCurrentPath();
	std::wstring newName = setNameDlg.name.GetString();
#else
	std::wstring pathRoot = MultiByteToWide(fileOperationController.GetCurrentPath());
	std::wstring newName = MultiByteToWide(setNameDlg.name.GetString());
#endif

	Message* sndMsg = CREATE_EMPTY_MESSAGE();
	FileOperationRequest request;
	request.verb.operation = FileOperationRequest::FileOperations::FO_Create;
	request.verb.fileType = FileOperationRequest::FileTypes::FT_Directory;
	request.dest = pathRoot + L'\\' + newName;

	sndMsg->setContentAndTypeId(request);

	fileOperationController.MessageSend(sndMsg);

	fileOperationController.SetOperationFileList({ request.dest });

	fileOperationController.SetOperation(CFileTransDialog::CFileOperationController::Operations::CreateFolder);
}
