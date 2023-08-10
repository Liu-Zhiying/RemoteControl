#ifndef _CONTROL_BASE_H
#define _CONTROL_BASE_H

#include <Windows.h>
#include "NetworkThreadEntry.h"

class CControllerBase
{
	HANDLE hNetworkThread;

public:
	CControllerBase() : hNetworkThread(INVALID_HANDLE_VALUE) {}
	virtual ~CControllerBase() { DeInitNetworkThread(); }

	void DeInitNetworkThread()
	{
		if (IsNetworkThreadInited())
		{
			DestroyNetworkThread(hNetworkThread);
			hNetworkThread = INVALID_HANDLE_VALUE;
		}
	}
	bool InitNetworkThread(HWND hOnwerWnd)
	{
		if (IsNetworkThreadInited())
			return true;
		hNetworkThread = CreateNetworkThread(hOnwerWnd);
		return IsNetworkThreadInited();
	}

	virtual LRESULT OnThreadReady(WPARAM wParam, LPARAM lParam) = 0;
	virtual LRESULT OnMessageRecv(WPARAM wParam, LPARAM lParam) = 0;
	virtual bool InitNetworkThread() = 0;

	void MessageSend(Message* pMsg) { PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)pMsg, 0); }
	void SocketInit(DWORD dwIpAddress,WORD wPort) { PostThreadMessage(GetThreadId(hNetworkThread), WM_INITSOCKET, dwIpAddress, wPort); }

	bool IsNetworkThreadInited() { return hNetworkThread != INVALID_HANDLE_VALUE; }
};

#endif
