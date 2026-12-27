#include "RemoteOperationDialogThread.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

IMPLEMENT_DYNAMIC(CRemoteOperationDialogThread, CWinThread)

LONG CRemoteOperationDialogThread::GetObjectCount()
{
	return InterlockedCompareExchange(&objectCount, 0, 0);
}

bool CRemoteOperationDialogThread::HasObjectExist()
{
	return InterlockedCompareExchange(&objectCount, 0, 0) != 0;
}

CRemoteOperationDialogThread::CRemoteOperationDialogThread()
{
	InterlockedAdd(&objectCount, 1);
}

CRemoteOperationDialogThread::~CRemoteOperationDialogThread()
{
	InterlockedAdd(&objectCount, -1);
}

BOOL CRemoteOperationDialogThread::InitInstance()
{
	// TODO: 在此添加专用代码和/或调用基类
	CWinThread::InitInstance();
	if (dialog.DoModal() == -1)
		MessageBox(NULL, _T("Progress dialog for operation creating failed\n"), _T("Error"), MB_OK);
	AfxPostQuitMessage(0);
	return TRUE;
}


int CRemoteOperationDialogThread::ExitInstance()
{
	// TODO: 在此添加专用代码和/或调用基类
	if (dialog.pFileList != NULL)
		DESTROY_TARGET_FILE_LIST(dialog.pFileList);
	return CWinThread::ExitInstance();
}

volatile LONG CRemoteOperationDialogThread::objectCount = 0;
