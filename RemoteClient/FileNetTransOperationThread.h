#pragma once
#include <afxwin.h>
#include "FileNetTransOperationDialog.h"


// CFileNetTransOperationThread

class CFileNetTransOperationThread : public CWinThread
{
	DECLARE_DYNCREATE(CFileNetTransOperationThread)
	static volatile LONG objectCount;
public:
	CFileNetTransOperationThread();           // 动态创建所使用的受保护的构造函数
	virtual ~CFileNetTransOperationThread();

	static bool HasObjectExist();
	static LONG GetObjectCount();
	CFileNetTransOperationDialog dialog;
	virtual BOOL InitInstance();
	virtual int ExitInstance();

protected:
	DECLARE_MESSAGE_MAP()
};
