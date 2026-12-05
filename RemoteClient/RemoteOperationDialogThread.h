#pragma once
#include <afxwin.h>
#include "RemoteOperationDialog.h"
#include "resource.h"
#include <list>
#include <string>

class CRemoteOperationDialogThread :
    public CWinThread
{
    static volatile LONG objectCount;
    DECLARE_DYNAMIC(CRemoteOperationDialogThread)
public:
    static bool HasObjectExist();
    static LONG GetObjectCount();
    CRemoteOperationDialog dialog;
    CRemoteOperationDialogThread();
    virtual ~CRemoteOperationDialogThread();
    virtual BOOL InitInstance();
    virtual int ExitInstance();
};

#define CREATE_TARGET_FILE_LIST() (new std::list<std::wstring>())
#define DESTROY_TARGET_FILE_LIST(files) delete ((std::list<std::wstring>*)(files))

