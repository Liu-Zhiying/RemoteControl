#include "NetworkThreadEntry.h"
#include <stdint.h>

Message* CreateEmptyMessage() { return new Message(); }
void DestroyMessage(Message* pMsg) { delete pMsg; }

unsigned NetworkThreadEtry(void* param)
{
	MSG msg = {};
	SOCKET clientSock = INVALID_SOCKET;

	//初始化消息队列并通知窗口
	//不调用消息函数，线程是没有消息队列的
	PeekMessage(&msg, NULL, WM_USER, WM_USER, PM_NOREMOVE);
	PostMessage((HWND)param, WM_THREADREADY, THREAD_READY_MSGLOOP, NULL);

	//等待消息 WM_QUIT 退出
	while (GetMessage(&msg, 0, NULL, NULL))
	{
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
				PostMessage((HWND)param, WM_THREADREADY, THREAD_READY_SOCKET_FAILED, NULL);
				break;
			}

			if (connect(clientSock, (sockaddr*)&addr, sizeof addr))
			{
				PostMessage((HWND)param, WM_THREADREADY, THREAD_READY_SOCKET_FAILED, NULL);
				break;
			}

			PostMessage((HWND)param, WM_THREADREADY, THREAD_READY_SOCKET_OK, NULL);
			break;
		}
		//窗口要求send数据（会接收回复）
		case WM_SENDMSG:
		{
			Message* sendMsg = (Message*)msg.wParam;
			if (sendMsg != NULL)
			{
				MessageWriterHelper msgSender;
				MessageReaderHelper msgRecver;
				Message* recvMsg = CreateEmptyMessage();
				PDestroyMessage pMessageDestroyer = (PDestroyMessage)msg.lParam;
				bool failed = false;
				msgRecver.initMessage(recvMsg);
				msgSender.initMessage(sendMsg);

				do
				{
					int operateLen = 0;

					do
					{
						ReadWriteOperation operation = msgSender.getNextWriteOperation();
						operateLen = send(clientSock, (char*)operation.dataStart, (int)operation.dataByteLen, 0);
						if (operateLen <= 0 && WSAGetLastError() != EINTR)
						{
							failed = true;
							break;
						}
					} while (!msgSender.writeOperationFeedback(operateLen, false));

					if (failed)
						break;

					do
					{
						ReadWriteOperation operation = msgRecver.getNextReadOperation();
						operateLen = recv(clientSock, (char*)operation.dataStart, (int)operation.dataByteLen, 0);
						if (operateLen <= 0 && WSAGetLastError() != EINTR)
						{
							failed = true;
							break;
						}
					} while (!msgRecver.readOperationFeedback(operateLen, false));
				} while (false);

				if (failed)
				{
					DestroyMessage(recvMsg);
					recvMsg = NULL;
				}
				PostMessage((HWND)param, WM_RECVMSG, (WPARAM)recvMsg, (LPARAM)DestroyMessage);
				pMessageDestroyer(sendMsg);
			}
		}
		default:
		{
			continue;
		}
		}
	}

	if (clientSock != INVALID_SOCKET)
		closesocket(clientSock);

	return 0;
}