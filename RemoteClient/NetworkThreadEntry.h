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

//传输路径检查
#define TRRANS_PATH_CHECK			1
//传输请求发送
#define TRANS_REQUEST_SEND			2
//传输调用结果（win32 err code ERROR_SUCCESS 代表成功）
#define TRANS_FUNCTION_RESULT		3

//Message*的创建和销毁
#define CREATE_EMPTY_MESSAGE() (new Message)
#define DESTROY_MESSAGE(pMessage) delete ((Message*)(pMessage))

//std::wstring（路径）的创建和销毁
#define CREATE_EMPTY_PATH()		(new std::wstring)
#define DELETE_PATH(pPath)		delete ((std::wstring*)(pPath))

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
//wParam Ptr for remote path.
//lParam Ptr for local path.
#define WM_SENDFILES (WM_USER + 5)
//wParam Ptr for remote path.
//lParam Ptr for local path.
#define WM_RECVFILES (WM_USER + 6)
//wParam win32 err code.
//lParam step code for trans
#define WM_SENDFILES_RESULT (WM_USER + 7)
//wParam win32 err code.
//lParam step code for trans
#define WM_RECVFILES_RESULT (WM_USER + 8)

#endif // !_NETWORK_THREAD_ENTRY_H

