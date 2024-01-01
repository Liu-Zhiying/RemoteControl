#ifndef _NETWORK_THREAD_ENTRY_H
#define _NETWORK_THREAD_ENTRY_H

#include <afx.h>
#include <process.h>
#include "Server Files/Protocols.h"

//线程 消息循环 就绪，可以 传递 消息
#define THREAD_READY_MSGLOOP 1
//Socket 就绪 可以 发送 数据
#define THREAD_READY_SOCKET_READY 2
//Socket 操作 失败
#define THREAD_READY_SOCKET_FAILED 3

//Message*的创建和销毁
#define CREATE_EMPTY_MESSAGE() (new Message)
#define DESTROY_MESSAGE(pMessage) delete ((Message*)(pMessage))

//线程入口函数
unsigned WINAPI NetworkThreadEtry(void* param);

//创建和窗口绑定的网络IO线程
#define CreateNetworkThread(hWnd) (HANDLE)_beginthreadex(NULL, 0, NetworkThreadEtry, hWnd, 0, NULL)
#define DestroyNetworkThread(hThread) {									\
	PostThreadMessage(GetThreadId(hThread), WM_QUIT, 0, 0);				\
	WaitForSingleObject(hThread, INFINITE);								\
	CloseHandle(hThread);												\
}

//wParam: Status (THREAD_READY_*)
//lParam: null
#define WM_THREADNOTIFY (WM_USER + 1)
//wParam: IPAddress (DWORD)
//lParam: Port (WORD)
#define WM_INITSOCKET (WM_USER + 2)
//wParam: Ptr for a Message object (Message*)
//lParam: 0
#define WM_SENDMSG (WM_USER + 3)
//wParam: Ptr for a Message object (Message*)
//lParam: 0
#define WM_RECVMSG (WM_USER + 4)

#endif // !_NETWORK_THREAD_ENTRY_H

