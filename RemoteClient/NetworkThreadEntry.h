#ifndef _NETWORK_THREAD_ENTRY_H
#define _NETWORK_THREAD_ENTRY_H

#include "Server Files//Protocols.h"
#include <Windows.h>

#define THREAD_READY_MSGLOOP 1
#define THREAD_READY_SOCKET_OK 2
#define THREAD_READY_SOCKET_FAILED 3

//Message*的创建和销毁
Message* CreateEmptyMessage();
void DestroyMessage(Message* pMsg);
//销毁Message*的函数指针
typedef void (*PDestroyMessage)(Message*);

//线程入口函数
unsigned NetworkThreadEtry(void* param);

//创建和窗口绑定的网络IO线程
#define CreateNetworkThread(hWnd) (HANDLE)_beginthreadex(NULL, 0, NetworkThreadEtry, hWnd, 0, NULL)
#define DestroyNetworkThread(hThread) {									\
	PostThreadMessage(GetThreadId(hThread), WM_QUIT, 0, 0);				\
	WaitForSingleObject(hThread, INFINITE);								\
	CloseHandle(hThread);												\
}

//wParam: Status (THREAD_READY_*)
//lParam: null
#define WM_THREADREADY (WM_USER + 1)
//wParam: IPAddress (DWORD)
//lParam: Port (WORD)
#define WM_INITSOCKET (WM_USER + 2)
//wParam: Ptr for a Message object (Message*)
//lParam: Destoryer for wParam (PDestroyMessage)
#define WM_SENDMSG (WM_USER + 3)
#define WM_RECVMSG (WM_USER + 4)

#endif // !_NETWORK_THREAD_ENTRY_H

