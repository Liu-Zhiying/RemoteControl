
#include "Sockets.h"
#include "Protocols.h"
#include "FileOperations.h"

#include <Windows.h>
#include <stdio.h>
#include <string>

//调试模式的一些输出
#ifdef _DEBUG

#define WPREFIX(str) L##str
#define WSTR(str) WPREFIX(str)
#define dbgprintf(...) { fprintf(stderr, "%s,%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); }
#define dbgwprintf(...) { fwprintf(stderr, L"%s,%d: ", WSTR(__FILE__), __LINE__); fwprintf(stderr, __VA_ARGS__); }
#else
#define dbgprintf(...)
#define dbgwprintf(...)
#endif // !_DEBUG


bool DealFileOperationRequest(Message& msg, SOCKET clientSock)
{
	bool success = true;
	FileOperationRequest request;
	request.parseFromRawData(msg.getContentPtr(), msg.getContentByteLen());
	switch (request.verb.operation)
	{
	case FileOperations::List:
	{
		OperationResult failedResult = {};
		FileListResult result;
		Message sendMsg;
		MessageWriterHelper msgSender;
		int sendLen;
		bool listSuccess = true;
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
			sendMsg.setContentAndTypeId(Message::FileListResultType, &result);
		}
		else
		{
			if (ListDirectory(request.dest.c_str(), result.infos))
				sendMsg.setContentAndTypeId(Message::FileListResultType, &result);
			else
				sendMsg.setContentAndTypeId(Message::OperationResultType, sizeof failedResult, &failedResult);
		}
		msgSender.initMessage(&sendMsg);
		do
		{
			ReadWriteOperation operation = msgSender.getNextWriteOperation();
			sendLen = send(clientSock, (char*)operation.dataStart, (int)operation.dataByteLen, 0);
			if (sendLen <= 0 && WSAGetLastError() != EINTR)
			{
				success = false;
				break;
			}
		} while (!msgSender.writeOperationFeedback(sendLen, false));
		break;
	}
	default:
	{
		break;
	}
	}
	return success;
}

int main(int argc, char** argv)
{
	//初始化socket库
	if (!SockLibInit::isInited())
	{
		MessageBoxW(NULL, L"Ws2_32 library can not be initialized", L"Error", MB_OK);
	}

	//（对于子进程）使用父进程给的句柄进行通讯
	if (argc > 1)
	{
		SOCKET clientSock = NULL;
		sscanf_s(argv[1], "%p", (void**)&clientSock);
		Message recvMsg;
		MessageReaderHelper msgReader;
		bool continueLoop = true;
		int recvLen = 0;
		do
		{
			msgReader.initMessage(&recvMsg);
			do
			{
				ReadWriteOperation operation = msgReader.getNextReadOperation();
				recvLen = recv(clientSock, (char*)operation.dataStart, (int)operation.dataByteLen, 0);
				if (recvLen <= 0 && WSAGetLastError() != EINTR)
				{
					dbgprintf("Recv Client Msg Err\n");
					continueLoop = false;
					break;
				}
			} while (!msgReader.readOperationFeedback(recvLen, false));

			if (msgReader.getFlags() & READWRITE_FLAG_FALED)
			{
				dbgprintf("CRC Check Error!\n");
				continueLoop = false;
				break;
			}
			else
			{
				typeid_t id = recvMsg.getTypeId();
				switch (id)
				{
				case Message::MessageTypeIds::FileOperationRequestType:
				{
					if (!DealFileOperationRequest(recvMsg, clientSock))
						continueLoop = false;
					break;
				}
				}
			}

		} while (continueLoop);
		closesocket(clientSock);
		return 0;
	}

	//用于启动信进程，这里提前填充可执行文件的路径
	WCHAR wszNewProcessCommand[MAX_PATH + 32] = {};
	GetModuleFileNameW(GetModuleHandleW(NULL), wszNewProcessCommand, sizeof wszNewProcessCommand / sizeof wszNewProcessCommand[0]);
	size_t mainModuleEndCharIndex = wcslen(wszNewProcessCommand);
	//字符结束符号替换为空格，后面会追加内容
	wszNewProcessCommand[mainModuleEndCharIndex] = L' ';

	//开始监听
	ListenSocket sock;
	if (!sock.startListen(9000))
	{
		while (true)
		{
			//接受socket
			SOCKET clientSock = sock.acceptSocket(NULL, 0);
			HANDLE clientSockCopy = NULL;
			bool newProcessCreated = false;

			if (clientSock != NULL)
			{
				dbgprintf("New Client Connected\n");
				if (DuplicateHandle(GetCurrentProcess(), (HANDLE)clientSock,
					GetCurrentProcess(), &clientSockCopy, 0, TRUE,
					DUPLICATE_CLOSE_SOURCE | DUPLICATE_SAME_ACCESS))
				{
					//在命令行中追加句柄的值
					swprintf_s(&wszNewProcessCommand[mainModuleEndCharIndex + 1], 32, L"%p", clientSockCopy);

					STARTUPINFOW startInfo = {};
					PROCESS_INFORMATION processInfo = {};
					startInfo.cb = sizeof startInfo;
					//拉起新进程，处理任务
					if (CreateProcessW(NULL, wszNewProcessCommand, NULL, NULL, TRUE, 0, NULL, NULL, &startInfo, &processInfo))
					{
						dbgprintf("Create New Process Successful\n");
						CloseHandle(processInfo.hThread);
						CloseHandle(processInfo.hProcess);
						newProcessCreated = true;
					}
					closesocket((SOCKET)clientSockCopy);
				}
			}

			if (!newProcessCreated)
			{
				dbgprintf("Create New Process Failed\n");
			}
		}
	}
	else
	{
		dbgprintf("Listen Failed\n");
	}
}