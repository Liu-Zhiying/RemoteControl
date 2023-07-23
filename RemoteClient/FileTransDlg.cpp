// FileTransDlg.cpp: 实现文件
//

#include "RemoteClient.h"
#include "afxdialogex.h"
#include "FileTransDlg.h"
#include "Server Files/Protocols.h"
#include "PathReader.h"
#include "NetworkThreadEntry.h"
#include "StringExt.h"
#include <process.h>
#include <stdio.h>

// CFileTransDlg 对话框

IMPLEMENT_DYNAMIC(CFileTransDlg, CDialogEx)

CFileTransDlg::CFileTransDlg(DWORD dwIpAddress, WORD wPort, CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_FILETRANS_DIALOG, pParent),
	  hNetworkThread(INVALID_HANDLE_VALUE),
	  dwIpAddress(dwIpAddress),
	  wPort(wPort),
	  lastSelectedItem(NULL)
{
	HMODULE hShell32 = LoadLibraryW(L"shell32.dll");

	viewImageList.Create(32, 32, ILC_COLOR32, 3, 1);

	if (hShell32 != NULL)
	{
		CBitmap bitmap;

		//文件图标
		viewImageList.Add(LoadIconW(hShell32, MAKEINTRESOURCE(1)));
		//文件夹图标
		viewImageList.Add(LoadIconW(hShell32, MAKEINTRESOURCE(4)));
		//磁盘图标
		viewImageList.Add(LoadIconW(hShell32, MAKEINTRESOURCE(9)));

		FreeLibrary(hShell32);
	}
}

CFileTransDlg::~CFileTransDlg()
{
	//退出线程
	if (hNetworkThread != INVALID_HANDLE_VALUE)
		DestroyNetworkThread(hNetworkThread);
}

void CFileTransDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_VIEW, viewCtrl);
	DDX_Control(pDX, IDC_PATH, pathCtrl);
	DDX_Control(pDX, IDC_STATUS, statusText);
}

BEGIN_MESSAGE_MAP(CFileTransDlg, CDialogEx)
	ON_MESSAGE(WM_THREADREADY, OnThreadReady)
	ON_MESSAGE(WM_RECVMSG, OnMessageRecv)
	ON_WM_SHOWWINDOW()
	ON_NOTIFY(TVN_ITEMCHANGED, IDC_VIEW, &CFileTransDlg::OnTvnItemChangedView)
END_MESSAGE_MAP()

LRESULT CFileTransDlg::OnThreadReady(WPARAM wParam, LPARAM lParam)
{
	switch (wParam)
	{
	case THREAD_READY_MSGLOOP:
	{
		//命令网络线程初始化SOCKET

		statusText.SetWindowTextW(_T("Network thread ready!"));

		PostThreadMessage(GetThreadId(hNetworkThread), WM_INITSOCKET, dwIpAddress, wPort);
		break;
	}
	case THREAD_READY_SOCKET_OK:
	{
		//开启控件
		TCHAR szBuffer[40] = {};

		_stprintf_s(szBuffer, _T("%u.%u.%u.%u:%u"),
			((dwIpAddress >> 24) & 0xff),
			((dwIpAddress >> 16) & 0xff),
			((dwIpAddress >> 8) & 0xff),
			(dwIpAddress & 0xff),
			wPort);

		viewCtrl.SetImageList(&viewImageList, TVSIL_NORMAL);

		
		GetDlgItem(IDC_SERVER)->EnableWindow(true);
		GetDlgItem(IDC_SERVER)->SetWindowText(szBuffer);

		FileOperationRequest request;
		Message* sendMsg = CreateEmptyMessage();

		request.verb.operation = FileOperations::List;

		sendMsg->setContentAndTypeId(Message::MessageTypeIds::FileOperationRequestType, &request);

		statusText.SetWindowTextW(_T("Socket ready!"));

		PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)sendMsg, (LPARAM)DestroyMessage);
		break;
	}
	case THREAD_READY_SOCKET_FAILED:
	{

		statusText.SetWindowTextW(_T("Socket initialization failed!"));

		//关闭窗口
		MessageBox(_T("Socket initlization error!"), _T("Initilization Error:"), MB_OK);
		EndDialog(0);
	}
	default:
	{
		break;
	}
	}
	return 0;
}


void CFileTransDlg::OnShowWindow(BOOL bShow, UINT nStatus)
{
	CDialogEx::OnShowWindow(bShow, nStatus);

	// TODO: 在此处添加消息处理程序代码

	//创建专用的线程用于网络IO，使用Windows消息机制通讯
	hNetworkThread = CreateNetworkThread(GetSafeHwnd());
	if (hNetworkThread == INVALID_HANDLE_VALUE)
	{
		statusText.SetWindowTextW(_T("Network thread initialization failed!"));
		EndDialog(0);
	}
}

LRESULT CFileTransDlg::OnMessageRecv(WPARAM wParam, LPARAM lParam)
{
	Message* pMessage = (Message*)wParam;
	PDestroyMessage pMessageDestroyer = (PDestroyMessage)lParam;
	if (pMessage != NULL)
	{
		switch (pMessage->getTypeId())
		{
		
		case Message::FileListResultType:
		{
			//获取结果
			FileListResult result;
			result.parseFromRawData(pMessage->getContentPtr(), pMessage->getContentByteLen());

			//更新控件 Begin

			//获取插入的父节点
			HTREEITEM hCurViewItem = viewCtrl.GetSelectedItem();
			if (hCurViewItem == NULL)
				hCurViewItem = TVI_ROOT;

			//按照结果依次插入元素 Begin

#if !defined(UNICODE) && !defined(_UNICODE)

#error "Code for ansi version is not finished!"

			for (size_t index = 0; index < result.infos.size(); ++index)
			{
				viewCtrl.InsertItem(result.infos.at(index).cFileName, hCurViewItem, TVI_LAST);
			}
#else
			

			int imageIndex = hCurViewItem == TVI_ROOT ? 2 : 0;
			for (size_t index = 0; index < result.infos.size(); ++index)
			{
				if (!wcscmp(result.infos.at(index).cFileName, L"..") ||
					!wcscmp(result.infos.at(index).cFileName, L"."))
					continue;

				if (imageIndex != 2)
					imageIndex = result.infos.at(index).dwFileAttributes
					& FILE_ATTRIBUTE_DIRECTORY ? 1 : 0;
				HTREEITEM hItem = viewCtrl.InsertItem(
					result.infos.at(index).cFileName,
					imageIndex,
					imageIndex,
					hCurViewItem, TVI_LAST);

				DWORD_PTR dwItemData = wcslen(result.infos.at(index).cFileName);
				dwItemData |= result.infos.at(index).dwFileAttributes
					& FILE_ATTRIBUTE_DIRECTORY ? 0x80000000 : 0;
				viewCtrl.SetItemData(hItem, dwItemData);
			}
#endif

			//按照结果依次插入元素 End

			//更新控件 End

			break;
		}
		default:
		{
			break;
		}
		}
		if (pMessageDestroyer != NULL)
			pMessageDestroyer(pMessage);
	}

	
	GetDlgItem(IDC_PATH)->EnableWindow(true);
	GetDlgItem(IDC_VIEW)->EnableWindow(true);

	statusText.SetWindowTextW(_T("Operation finished!"));

	return 0;
}


void CFileTransDlg::OnTvnItemChangedView(NMHDR* pNMHDR, LRESULT* pResult)
{
	NMTVITEMCHANGE* pNMTVItemChange = reinterpret_cast<NMTVITEMCHANGE*>(pNMHDR);
	
	// TODO: 在此添加控件通知处理程序代码

	//删除上一个选中节点元素的所有子元素
	//如果该节点和现在的选中节点无父子关系且有节点的话
	//此举是为了节约内存
	if (pNMTVItemChange->hItem != lastSelectedItem)
	{
		if (lastSelectedItem != NULL)
		{
			
			bool isParent = false;
			HTREEITEM parent = pNMTVItemChange->hItem;
			do
			{
				if (parent == lastSelectedItem)
				{
					isParent = true;
					break;
				}
				parent = viewCtrl.GetParentItem(parent);
			} while (parent != NULL);
			if (!isParent)
			{
				HTREEITEM child;
				child = viewCtrl.GetChildItem(lastSelectedItem);
				while (child != NULL)
				{
					viewCtrl.DeleteItem(child);
					child = viewCtrl.GetChildItem(lastSelectedItem);
				}
			}
		}
		lastSelectedItem = pNMTVItemChange->hItem;
	}

	
	CString path;
	//发送请求，列出目录，发送请求
	if (pNMTVItemChange->hItem != NULL && pNMTVItemChange->uStateNew & TVIS_SELECTED)
	{
		//是目录才执行
		if (viewCtrl.GetItemData(pNMTVItemChange->hItem) & 0x80000000)
		{
			HTREEITEM root = pNMTVItemChange->hItem;
			//设置路径
			do
			{
				DWORD strLen = viewCtrl.GetItemData(root) & 0x7fffffff;
				CString temp = viewCtrl.GetItemText(root);
				temp.Delete(strLen, temp.GetLength() - strLen);
				path = temp + _T("\\") + path;
				root = viewCtrl.GetParentItem(root);
			} while (pNMTVItemChange->hItem != viewCtrl.GetRootItem()
				&& root != NULL);
			pathCtrl.SetWindowTextW(path);

			//准备请求包
			std::wstring path2 = path + L"*";

			FileOperationRequest request;
			Message* sendMsg = CreateEmptyMessage();

			request.verb.operation = FileOperations::List;
			request.dest.swap(path2);

			sendMsg->setContentAndTypeId(Message::MessageTypeIds::FileOperationRequestType, &request);

			//关闭控件
			GetDlgItem(IDC_PATH)->EnableWindow(false);
			GetDlgItem(IDC_VIEW)->EnableWindow(false);

			///更新状态
			statusText.SetWindowTextW(_T("List ") + path);

			//请求
			PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)sendMsg, (LPARAM)DestroyMessage);
		}
	}

	*pResult = 0;
}
