#include "NetworkThreadEntry.h"
#include "FileNetTransOperationProgressCallback.h"
#include "Server Files/Utils.h"
#include "Server Files/FileOperations.h"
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
	timeval timeout = {};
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
			timeout = { 0, 20000 };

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
			timeout = {};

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
				break;
			}
			case WM_SENDFILES:
			{
				std::wstring* pRemotePath = (std::wstring*)msg.wParam;
				std::wstring* pLocalPath = (std::wstring*)msg.lParam;

				DWORD attribute = GetFileAttributesW(pLocalPath->c_str());

				if (attribute == INVALID_FILE_ATTRIBUTES)
				{
					PostMessage((HWND)param, WM_SENDFILES_RESULT, TRRANS_PATH_CHECK, GetLastError());
					continue;
				}

				MessageWriteHelper writter;
				FileOperationRequest request;
				Message message;
				request.verb.operation = FileOperationRequest::FileOperations::FO_Upload;
				request.verb.flags = FileOperationRequest::FileOperationFlags::FOF_ShowProgess;
				request.verb.fileType = attribute & FILE_ATTRIBUTE_DIRECTORY ? FileOperationRequest::FileTypes::FT_Directory : FileOperationRequest::FileTypes::FT_SingleFile;
				request.dest = *pRemotePath;

				message.setContentAndTypeId(request);

				if (!WriteAMessage(writter, message, clientSock))
				{
					PostMessage((HWND)param, WM_SENDFILES_RESULT, TRANS_REQUEST_SEND, WSAGetLastError());
					continue;
				}

				DWORD errCode = 0;

				FileNetTransOperationProgressCallback callback((HWND)param);

				bool ok = SendFileTree(*pLocalPath, errCode, clientSock, &callback);

				if (ok)
					PostMessage((HWND)param, WM_SENDFILES_RESULT, TRANS_FUNCTION_RESULT, ERROR_SUCCESS);
				else
					PostMessage((HWND)param, WM_SENDFILES_RESULT, TRANS_FUNCTION_RESULT, errCode != ERROR_SUCCESS ? errCode : ERROR_TIMEOUT);

				DELETE_PATH(pLocalPath);
				DELETE_PATH(pRemotePath);
				break;
			}
			case WM_RECVFILES:
			{
				std::wstring* pRemotePath = (std::wstring*)msg.wParam;
				std::wstring* pLocalPath = (std::wstring*)msg.lParam;

				DWORD attribute = GetFileAttributesW(pLocalPath->c_str());

				if (attribute == INVALID_FILE_ATTRIBUTES)
				{
					PostMessage((HWND)param, WM_RECVFILES_RESULT, TRRANS_PATH_CHECK, GetLastError());
					continue;
				}

				if (!(attribute & FILE_ATTRIBUTE_DIRECTORY))
				{
					PostMessage((HWND)param, WM_RECVFILES_RESULT, TRRANS_PATH_CHECK, ERROR_DIRECTORY);
					continue;
				}

				MessageWriteHelper writter;
				FileOperationRequest request;
				Message message;
				request.verb.operation = FileOperationRequest::FileOperations::FO_Download;
				request.verb.flags = FileOperationRequest::FileOperationFlags::FOF_ShowProgess;
				request.verb.fileType = 0;
				request.src = *pRemotePath;

				message.setContentAndTypeId(request);

				if (!WriteAMessage(writter, message, clientSock))
				{
					PostMessage((HWND)param, WM_RECVFILES_RESULT, TRANS_REQUEST_SEND, WSAGetLastError());
					continue;
				}

				DWORD errCode = 0;

				FileNetTransOperationProgressCallback callback((HWND)param);

				bool ok = ReceiveFileTree(*pLocalPath, errCode, clientSock, &callback);

				if (ok)
					PostMessage((HWND)param, WM_RECVFILES_RESULT, TRANS_FUNCTION_RESULT, ERROR_SUCCESS);
				else
					PostMessage((HWND)param, WM_RECVFILES_RESULT, TRANS_FUNCTION_RESULT, errCode != ERROR_SUCCESS ? errCode : ERROR_TIMEOUT);

				DELETE_PATH(pLocalPath);
				DELETE_PATH(pRemotePath);
				break;
			}
			default:
			{
				continue;
			}
			}
		}

		Sleep(0);
	}

	if (clientSock != INVALID_SOCKET)
		closesocket(clientSock);

	DESTROY_MESSAGE(recvMsg);

	return 0;
}