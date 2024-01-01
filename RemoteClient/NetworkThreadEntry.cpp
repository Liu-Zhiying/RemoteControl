#include "NetworkThreadEntry.h"
#include "Server Files/Utils.h"
#include <stdint.h>


#ifdef _DEBUG
#define new DEBUG_NEW
#endif

unsigned WINAPI NetworkThreadEtry(void* param)
{
	MSG msg = {};
	SOCKET clientSock = INVALID_SOCKET;

	//初始化消息队列并通知窗口
	//不调用消息函数，线程是没有消息队列的
	PeekMessage(&msg, NULL, WM_USER, WM_USER, PM_NOREMOVE);
	PostMessage((HWND)param, WM_THREADNOTIFY, THREAD_READY_MSGLOOP, NULL);

	FD_SET statusSet = {};
	const timeval timeout = {};

	MessageReadHelper msgRecver;
	Message* recvMsg = CREATE_EMPTY_MESSAGE();
	msgRecver.initMessage(*recvMsg);
	bool failed = false;
	bool failedMsgSent = false;
	const int enable = 1;

	//等待消息 WM_QUIT 退出
	while (true)
	{
		
		if (clientSock != INVALID_SOCKET && !failed)
		{
			FD_ZERO(&statusSet);
			FD_SET(clientSock, &statusSet);

			while (select((int)clientSock + 1, &statusSet, NULL, NULL, &timeout) > 0
				&& FD_ISSET(clientSock, &statusSet))
			{
				ReadWriteOperation operation = msgRecver.getNextReadOperation();
				int operateLen = recv(clientSock, (char*)operation.dataStart, (int)operation.dataByteLen, 0);

				if (msgRecver.readOperationFeedback(
					operateLen, operateLen <= 0 && WSAGetLastError() != EINTR))
				{
					if (msgRecver.getFlags() & ReadWriteFlags::RWF_Failed)
					{
						failed = true;
						break;
					}
					PostMessage((HWND)param, WM_RECVMSG, (WPARAM)recvMsg, NULL);
					recvMsg = CREATE_EMPTY_MESSAGE();
					msgRecver.initMessage(*recvMsg);
				}
			}
			FD_ZERO(&statusSet);
			FD_SET(clientSock, &statusSet);
			if (select((int)clientSock + 1, NULL, NULL, &statusSet, &timeout) > 0
				&& FD_ISSET(clientSock, &statusSet))
				failed = true;
		}

		if (failed && !failedMsgSent)
		{
			failedMsgSent = true;
			PostMessage((HWND)param, WM_THREADNOTIFY, THREAD_READY_SOCKET_FAILED, 0);
		}

		if (PeekMessage(&msg, 0, NULL, NULL, TRUE))
		{
			if (msg.message == WM_QUIT)
				break;
			switch (msg.message)
			{
				//初始化socket
			case WM_INITSOCKET:
			{
				sockaddr_in addr = {};
				addr.sin_addr.S_un.S_addr = htonl((uint32_t)msg.wParam);
				addr.sin_family = AF_INET;
				addr.sin_port = htons((unsigned short)msg.lParam);

				clientSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
				if (clientSock == INVALID_SOCKET)
				{
					failed = true;
					continue;
				}

				if (connect(clientSock, (sockaddr*)&addr, sizeof addr))
				{
					failed = true;
					continue;
				}

				if (setsockopt(clientSock, IPPROTO_TCP, TCP_NODELAY, (char*)&enable, sizeof(int)))
				{
					failed = true;
					continue;
				}

				PostMessage((HWND)param, WM_THREADNOTIFY, THREAD_READY_SOCKET_READY, NULL);
				break;
			}
			//窗口要求send数据（会接收回复）
			case WM_SENDMSG:
			{
				Message* sendMsg = (Message*)msg.wParam;
				if (sendMsg != NULL)
				{
					MessageWriteHelper msgSender;
					msgSender.initMessage(*sendMsg);

					int operateLen = 0;

					do
					{
						ReadWriteOperation operation = msgSender.getNextWriteOperation();
						operateLen = send(clientSock, (char*)operation.dataStart, (int)operation.dataByteLen, 0);
					} while (!msgSender.writeOperationFeedback(
						operateLen, operateLen < 0 && WSAGetLastError() != EINTR));

					if (msgSender.getFlags() & ReadWriteFlags::RWF_Failed)
					{
						failed = true;
						continue;
					}

					DESTROY_MESSAGE(sendMsg);
				}
			}
			default:
			{
				continue;
			}
			}
		}
	}

	if (clientSock != INVALID_SOCKET)
		closesocket(clientSock);

	DESTROY_MESSAGE(recvMsg);

	return 0;
}