#ifndef _CONTROL_BASE_H
#define _CONTROL_BASE_H

#include <afx.h>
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

	virtual LRESULT OnThreadReady(WPARAM wParam, LPARAM lParam) { return 0; }
	virtual LRESULT OnMessageRecv(WPARAM wParam, LPARAM lParam) { return 0; }

	static bool DecryptoMessage(Message* pMessage);
	static bool EncryptoMessage(Message* pMessage);

	static void MessageSend(HANDLE hThread, Message* pMsg);

	void MessageSend(Message* pMsg);
	void SocketInit(DWORD dwIpAddress, WORD wPort) { PostThreadMessage(GetThreadId(hNetworkThread), WM_INITSOCKET, dwIpAddress, wPort); }

	bool IsNetworkThreadInited() { return hNetworkThread != INVALID_HANDLE_VALUE; }
};

#endif
