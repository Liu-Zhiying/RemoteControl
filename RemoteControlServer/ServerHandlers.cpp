#include "ServerHandlers.h"
#include "FileOperations.h"
#include "ScreenCapture.h"
#include "WinInfo.h"
#include "dbgprint.h"
#include "ApplicationInit.h"
#include "Utils.h"
#include <string>
#include <algorithm>
#include <process.h>

bool ClientSocket::DealDeleteFileOperationRequest(FileOperationRequest& request, SOCKET clientSock)
{
	enum SyncStatus
	{
		DoneNotice = 0,
		FailedNotice = 1,
		NotworkMessageSendFailed = 2,
	};

	class DeleteOperationObject : DefaultOperationCallback
	{
	public:
		volatile LONG syncVar;
		volatile LPCWSTR pFileName;
		volatile bool isDirectory;
		bool done;
		DWORD dwErrCode;
		FileOperationRequest* request;
		DeleteOperationObject(FileOperationRequest* _request)
			: syncVar(0), request(_request), dwErrCode(ERROR_SUCCESS),
			pFileName(NULL), isDirectory(false), done(false) {}

		virtual CallFeedback DoNextNotice(LPCWSTR pFileName, bool isDirectory)
		{
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				if (InterlockedCompareExchange(&syncVar, SyncStatus::NotworkMessageSendFailed, SyncStatus::NotworkMessageSendFailed)
					== SyncStatus::NotworkMessageSendFailed)
					return CallFeedback::Cancel;
			}
			return CallFeedback::Continue;
		}

		virtual void DoneNotice(LPCWSTR pFileName, bool isDirectory)
		{
			DefaultOperationCallback::DoneNotice(pFileName, isDirectory);
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				this->pFileName = pFileName;
				this->isDirectory = isDirectory;
				syncVar = 1;
				while (true)
				{
					if (InterlockedCompareExchange(&syncVar, SyncStatus::DoneNotice, SyncStatus::DoneNotice)
						!= SyncStatus::DoneNotice)
						return;
				}
			}
		}
		virtual CallFeedback FailedNotice(LPCWSTR pFileName, bool isDirectory, DWORD dwErrCode)
		{
			DefaultOperationCallback::FailedNotice(pFileName, isDirectory, dwErrCode);
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				this->pFileName = pFileName;
				this->isDirectory = isDirectory;
				while (true)
				{
					LONG syncVarTemp = InterlockedCompareExchange(&syncVar, SyncStatus::DoneNotice, SyncStatus::DoneNotice);

					if (syncVarTemp == SyncStatus::NotworkMessageSendFailed)
					{
						syncVar = SyncStatus::DoneNotice;
						return CallFeedback::Cancel;
					}
					if (syncVar == SyncStatus::DoneNotice)
					{
						return CallFeedback::Retry;
					}
				}
			}
			return CallFeedback::Cancel;
		}
		void DoDeleteOperation()
		{
			done = DeleteFileTreeWithCallback(request->dest, dwErrCode, *this);
		}
		virtual ~DeleteOperationObject() {}
	} deleteObj(&request);

	auto funcObj = [](void* param) -> unsigned
		{
			DeleteOperationObject* object = (DeleteOperationObject*)param;
			object->DoDeleteOperation();
			return 0;
		};

	HANDLE threadHandle = (HANDLE)_beginthreadex(NULL, 16 * 1024 * 1024
		, funcObj, &deleteObj, 0, NULL);

	if (threadHandle != INVALID_HANDLE_VALUE && threadHandle != NULL)
	{
		Message msg;
		MessageWriteHelper writer;

		WaitForSingleObject(threadHandle, INFINITE);

		switch (deleteObj.syncVar)
		{
		case 1:
		{
			FileOperationResponse response;
			response.basicInfo.directory = deleteObj.isDirectory;
			response.basicInfo.status = FileOperationResponse::FileOperationResponseStatus::FORS_Ok;
			response.fileName = deleteObj.pFileName;

			msg.setContentAndTypeId(response);

			if (!WriteAMessage(writer, msg, clientSock))
				deleteObj.syncVar = SyncStatus::NotworkMessageSendFailed;
			else
				deleteObj.syncVar = SyncStatus::DoneNotice;
			break;
		}
		case 2:
		{
			FileOperationResponse response;

			MessageReadHelper reader;
			response.basicInfo.directory = deleteObj.isDirectory;
			response.basicInfo.status
				= FileOperationResponse::FileOperationResponseStatus::FORS_Failed |
				FileOperationResponse::FileOperationResponseStatus::FORS_CanRetry;
			response.fileName = deleteObj.pFileName;

			msg.setContentAndTypeId(response);

			if (!WriteAMessage(writer, msg, clientSock))
			{
				deleteObj.syncVar = SyncStatus::NotworkMessageSendFailed;
				break;
			}

			if (!ReadAMessage(reader, msg, clientSock) ||
				msg.getTypeId() != Message::MessageTypeIds::MT_OperationAnswerType)
			{
				deleteObj.syncVar = SyncStatus::NotworkMessageSendFailed;
				break;
			}

			OperationAnswer* answer = (OperationAnswer*)msg.getContentPtr();
			if (answer->operationAnswer == OperationAnswer::OperationAnswers::OA_Retry)
				deleteObj.syncVar = SyncStatus::DoneNotice;
			else
				deleteObj.syncVar = SyncStatus::NotworkMessageSendFailed;

			break;
		}
		default:
		{
			break;
		}
		}
		CloseHandle(threadHandle);

		OperationAnswer answer = {};
		answer.operationAnswer = deleteObj.done
			? OperationAnswer::OperationAnswers::OA_Success
			: OperationAnswer::OperationAnswers::OA_Failed;

		msg.setContentAndTypeId(answer);

		if (!WriteAMessage(writer, msg, clientSock))
			return false;

		return deleteObj.dwErrCode == ERROR_SUCCESS ||
			deleteObj.dwErrCode == ERROR_CANCELLED;
	}
	return false;
}

bool ClientSocket::DealListFileOperationRequest(FileOperationRequest& request, SOCKET clientSock)
{
	FileListResult result;
	Message sendMsg;

	MessageWriteHelper writer;
	bool listSuccess = true;
	bool success = true;
	if (!request.dest.size())
	{
		std::wstring letters = GetMountedPartitionLetters();
		size_t beg = 0, end = 0;
		for (end = 0; end < letters.size(); ++end)
		{
			if (letters[end] == L';')
			{
				std::wstring path = letters.substr(beg, end - beg) + L":";
				beg = ++end;
				FileInfo info = {};
				info.dwFileAttributes |= FILE_ATTRIBUTE_DIRECTORY;
				wcscpy_s(info.cFileName, sizeof info.cFileName / sizeof info.cFileName[0], path.c_str());
				result.infos.push_back(info);
			}
		}
		sendMsg.setContentAndTypeId(result);
	}
	else
	{
		DWORD dwErrCode;
		if (ListSubItems(request.dest.c_str(), result.infos, dwErrCode))
		{
			sendMsg.setContentAndTypeId(result);
		}
		else
		{
			OperationAnswer failedResult = {};
			failedResult.operationAnswer = OperationAnswer::OperationAnswers::OA_Failed;
			failedResult.win32ErrCode = dwErrCode;
			sendMsg.setContentAndTypeId(failedResult);
		}
	}

	if (!WriteAMessage(writer, sendMsg, clientSock))
		success = false;

	return success;
}
bool ClientSocket::DealFileOperationRequest(Message& msg, SOCKET clientSock, HANDLE hLockMutex)
{
	FileOperationRequest request;
	request.parseFromRawData(msg.getContentPtr(), msg.getContentByteLen());
	switch (request.verb.operation)
	{
	case FileOperationRequest::FileOperations::FO_List:
	{
		return DealListFileOperationRequest(request, clientSock);
	}
	case FileOperationRequest::FileOperations::FO_Delete:
	{
		return DealDeleteFileOperationRequest(request, clientSock);
	}
	default:
	{
		return false;
	}
	}
}

bool ClientSocket::DealRemoteControlRequest(Message& msg, SOCKET clientSock, HANDLE hLockMutex)
{

	if (hLockMutex == NULL)
		return false;

	DWORD objectState = WaitForSingleObject(hLockMutex, 0);

	if (objectState != WAIT_OBJECT_0)
	{
		OperationAnswer answer = {};
		MessageWriteHelper writer;
		answer.operationAnswer = OperationAnswer::OperationAnswers::OA_Failed;
		answer.win32ErrCode = GetLastError();
		WriteAMessage(writer, msg, clientSock);
	}
	else
	{
		const timeval no_wait = {};
		FD_SET fd_list = {};
		Message recvMsg;
		MessageReadHelper readHelper;
		MessageWriteHelper writer;

		readHelper.initMessage(recvMsg);
		while (true)
		{
			bool failed = false;
			FD_ZERO(&fd_list);
			FD_SET(clientSock, &fd_list);
			if (select((int)clientSock + 1, NULL, NULL, &fd_list, &no_wait) > 0
				&& FD_ISSET(clientSock, &fd_list))
				break;
			while (select((int)clientSock + 1, &fd_list, NULL, NULL, &no_wait) > 0
				&& FD_ISSET(clientSock, &fd_list))
			{
				ReadWriteOperation operation = readHelper.getNextReadOperation();
				int len = recv(clientSock, (char*)operation.dataStart, (int)operation.dataByteLen, 0);
				if (!readHelper.readOperationFeedback(len, len <= 0 && WSAGetLastError() != EINTR))
					break;
			}
			if (readHelper.getFlags() & ReadWriteFlags::RWF_Failed)
				break;
			else if (readHelper.getFlags() & ReadWriteFlags::RWF_Finished)
			{
				switch (recvMsg.getTypeId())
				{
				case Message::MessageTypeIds::MT_CursorPosType:
				{
					CursorPos* pPos = (CursorPos*)recvMsg.getContentPtr();
					SetCursorPos(pPos->x, pPos->y);
				}
				default:
					break;
				}
				readHelper.initMessage(recvMsg);
			}
			else
			{

				ULONGLONG start = GetTickCount64();

				ScreenImageTransHelper::fillMessageWithImage(msg,
					ScreenCapture::getInstance());

				ULONGLONG end = GetTickCount64() - start;

				printf("Image restore time used %lld\n", end);

				if (!WriteAMessage(writer, msg, clientSock))
					break;
			}
		}
		ReleaseMutex(hLockMutex);
	}
	return false;
}

void ClientSocket::RunHandler()
{
	Message recvMsg;
	MessageReadHelper reader;
	bool continueLoop = true;
	int recvLen = 0;
	{
		//发送服务器机器的系统信息
		Message writeMsg;
		MessageWriteHelper writer;
		WinKernelInfo kernelInfo = {};

		GetWinKernelInfo(&kernelInfo.kernelMajorVer, &kernelInfo.kernelMinorVer, &kernelInfo.arch);
		printf("kernel version = %d,%d\n", kernelInfo.kernelMajorVer, kernelInfo.kernelMinorVer);

		writeMsg.setContentAndTypeId(kernelInfo);

		if (!WriteAMessage(writer, writeMsg, clientSock))
		{
			closesocket(clientSock);
			return;
		}
	}

	do
	{
		//循环接收消息处理
		//失败则打印失败原因
		if (!ReadAMessage(reader, recvMsg, clientSock))
		{
			switch (reader.getFailedReason())
			{
			case ReadWriteFailedReason::RWFR_CrcError:
				dbgprintf("CRC Check Error!\n");
				break;
			case ReadWriteFailedReason::RWFR_Imcomplete:
				dbgprintf("IO read Error!\n");
				break;
			default:
				break;
			}
			continueLoop = false;
			break;
		}
		else
		{
			//成功则转移到对应处理函数处理
			typeid_t id = recvMsg.getTypeId();
			size_t index = 0;
			const size_t size = sizeof dealEntries / sizeof dealEntries[0];
			while (index < size)
			{
				if (dealEntries[index].msgTypeId == id)
				{
					(this->*(dealEntries[index].pDealFunc))(recvMsg,
						clientSock, Application::getInstance().getLockMutex());
					break;
				}
				++index;
			}
		}
	} while (continueLoop);
	dbgprintf("Client exited!\n");
}

ClientSocket::DealEntryInfo ClientSocket::dealEntries[2] =
{
	{ &DealFileOperationRequest, Message::MessageTypeIds::MT_FileOperationRequestType },
	{ &DealRemoteControlRequest, Message::MessageTypeIds::MT_RemoteControlRequest }
};

void ListenSocket::startListen(unsigned short port)
{
	listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (listener == INVALID_SOCKET)
	{
		MessageBoxW(NULL, L"Can not create socket!", L"Error:", MB_OK);
		return;
	}

	sockaddr_in addr{};

	addr.sin_family = AF_INET;
	addr.sin_port = htons(port);
	addr.sin_addr.S_un.S_addr = INADDR_ANY;

	if (bind(listener, (sockaddr*)&addr, sizeof addr))
	{
		closesocket(listener);
		listener = INVALID_SOCKET;
		MessageBoxW(NULL, L"Can not bind to target port!", L"Error:", MB_OK);
	}

	if (listen(listener, 10))
	{
		closesocket(listener);
		listener = INVALID_SOCKET;
		MessageBoxW(NULL, L"Can not start listen!", L"Error:", MB_OK);
	}

	//开始监听
	const int enable = 1;

	while (true)
	{
		//接受socket
		SOCKET clientSock = acceptSocket(NULL, 0);
		HANDLE clientSockCopy = NULL;

		if (clientSock != NULL)
		{
			dbgprintf("New Client Connected\n");
			//复制句柄，供子进程访问
			if (DuplicateHandle(GetCurrentProcess(), (HANDLE)clientSock,
				GetCurrentProcess(), &clientSockCopy, 0, TRUE,
				DUPLICATE_CLOSE_SOURCE | DUPLICATE_SAME_ACCESS))
			{
				//禁用nagle算法
				if (setsockopt((SOCKET)clientSockCopy, IPPROTO_TCP, TCP_NODELAY, (char*)&enable, sizeof(int)))
				{
					closesocket((SOCKET)clientSockCopy);
					continue;
				}

				//if (setsockopt((SOCKET)clientSockCopy, SOL_SOCKET, SO_RCVTIMEO, (char*)&RECV_TIMEOUT, sizeof(DWORD)))
				//{
				//	closesocket((SOCKET)clientSockCopy);
				//	continue;
				//}

				//在命令行中追加句柄的值
				WCHAR strBuffer[32] = {};
				std::wstring newProcessCommand = Application::getInstance().getAppPath() + L" ";
				swprintf_s(strBuffer, 32, L"%p", clientSockCopy);
				newProcessCommand += strBuffer;

				STARTUPINFOW startInfo = {};
				PROCESS_INFORMATION processInfo = {};
				startInfo.cb = sizeof startInfo;

				//拉起新进程，处理任务
				if (CreateProcessW(NULL, (LPWSTR)newProcessCommand.c_str(), NULL, NULL, TRUE, 0, NULL, NULL, &startInfo, &processInfo))
				{
					dbgprintf("Create New Process Successful\n");
					CloseHandle(processInfo.hThread);
					CloseHandle(processInfo.hProcess);
				}
				else
				{
					dbgprintf("Create New Process Failed\n");
				}
				closesocket((SOCKET)clientSockCopy);
			}
			closesocket(clientSock);
		}
	}
}

SOCKET ListenSocket::acceptSocket(sockaddr* addr, int* addrlen)
{
	if (listener != INVALID_SOCKET)
		return accept(listener, addr, addrlen);
	else
		return INVALID_SOCKET;
}

void ListenSocket::endListen()
{
	if (listener != INVALID_SOCKET)
		closesocket(listener);
}

ListenSocket::~ListenSocket()
{
	endListen();
}