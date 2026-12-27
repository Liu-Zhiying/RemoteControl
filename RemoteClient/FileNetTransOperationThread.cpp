// CFileNetTransOperationThread.cpp: 实现文件
//

#include "RemoteClient.h"
#include "FileNetTransOperationThread.h"

// CFileNetTransOperationThread

IMPLEMENT_DYNCREATE(CFileNetTransOperationThread, CWinThread)

CFileNetTransOperationThread::CFileNetTransOperationThread()
{
	InterlockedAdd(&objectCount, 1);
}

CFileNetTransOperationThread::~CFileNetTransOperationThread()
{
	InterlockedAdd(&objectCount, -1);
}

bool CFileNetTransOperationThread::HasObjectExist()
{
	return InterlockedCompareExchange(&objectCount, 0, 0) != 0;
}

LONG CFileNetTransOperationThread::GetObjectCount()
{
	return InterlockedCompareExchange(&objectCount, 0, 0);
}

BOOL CFileNetTransOperationThread::InitInstance()
{
	// TODO:    在此执行任意逐线程初始化
	CWinThread::InitInstance();
	if (dialog.DoModal() == -1)
		MessageBox(NULL, _T("Progress dialog for operation creating failed\n"), _T("Error"), MB_OK);
	AfxPostQuitMessage(0);
	return TRUE;
}

int CFileNetTransOperationThread::ExitInstance()
{
	// TODO:    在此执行任意逐线程清理
	return CWinThread::ExitInstance();
}

BEGIN_MESSAGE_MAP(CFileNetTransOperationThread, CWinThread)
END_MESSAGE_MAP()

// CFileNetTransOperationThread 消息处理程序

volatile LONG CFileNetTransOperationThread::objectCount = 0;
