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
// 目标等待 200 微秒		
void DelayAwhile()
{
	LARGE_INTEGER start, current, freq;
	QueryPerformanceFrequency(&freq);
	QueryPerformanceCounter(&start);
	LONGLONG targetTicks = freq.QuadPart * 200 / 1000000;
	do {
			QueryPerformanceCounter(&current);
	} while (current.QuadPart - start.QuadPart < targetTicks);
}

bool ClientSocket::DealDeleteFileOperationRequest(FileOperationRequest& request, SOCKET clientSock)
{
	class DeleteOperationObject : DefaultDeleteOperationCallback
	{
	public:
		bool done;
		DWORD dwErrCode;
		FileOperationRequest* request;
		SOCKET clientSock;
		bool failed;
		DeleteOperationObject(FileOperationRequest* _request, SOCKET _clientSock)
			: request(_request), dwErrCode(ERROR_SUCCESS),
			done(false), clientSock(_clientSock), failed(false) {}

		virtual CallFeedback DoNextNotice(LPCWSTR pFileName, bool isDirectory)
		{
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				u_long bytesAvailable = 0;
				int ret = ioctlsocket(clientSock, FIONREAD, &bytesAvailable);

				if (ret == 0 && bytesAvailable != 0)
				{
					Message msg;
					MessageReadHelper reader;
					if (!ReadAMessage(reader, msg, clientSock) ||
						msg.getTypeId() != Message::MessageTypeIds::MT_OperationAnswerType)
						return CallFeedback::Continue;

					OperationAnswer* answer = (OperationAnswer*)msg.getContentPtr();
					if (answer->operationAnswer != OperationAnswer::OperationAnswers::OA_Cancel &&
						answer->operationAnswer != OperationAnswer::OperationAnswers::OA_Failed)
						return CallFeedback::Continue;
					else
						return CallFeedback::Cancel;
				}
			}

			if (failed)
				return CallFeedback::Cancel;

			return CallFeedback::Continue;
		}

		virtual void DoneNotice(LPCWSTR pFileName, bool isDirectory)
		{
			DefaultDeleteOperationCallback::DoneNotice(pFileName, isDirectory);
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				Message msg;
				MessageWriteHelper writer;
				FileOperationResponse response;
				response.basicInfo.directory = isDirectory;
				response.basicInfo.status = FileOperationResponse::FileOperationResponseStatus::FORS_Ok;
				response.sourceFileName = pFileName;

				msg.setContentAndTypeId(response);

				if (!WriteAMessage(writer, msg, clientSock))
					failed = true;

				DelayAwhile();
			}
		}
		virtual CallFeedback FailedNotice(LPCWSTR pFileName, bool isDirectory, DWORD dwErrCode)
		{
			DefaultDeleteOperationCallback::FailedNotice(pFileName, isDirectory, dwErrCode);
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				FileOperationResponse response;
				Message msg;
				MessageWriteHelper writer;
				MessageReadHelper reader;
				response.basicInfo.directory = isDirectory;
				response.basicInfo.status
					= FileOperationResponse::FileOperationResponseStatus::FORS_Failed |
					FileOperationResponse::FileOperationResponseStatus::FORS_CanRetry;
				response.sourceFileName = pFileName;

				msg.setContentAndTypeId(response);

				if (!WriteAMessage(writer, msg, clientSock))
					return CallFeedback::Cancel;

				if (!ReadAMessage(reader, msg, clientSock) ||
					msg.getTypeId() != Message::MessageTypeIds::MT_OperationAnswerType)
					return CallFeedback::Cancel;

				OperationAnswer* answer = (OperationAnswer*)msg.getContentPtr();
				if (answer->operationAnswer == OperationAnswer::OperationAnswers::OA_Retry)
					return CallFeedback::Retry;
				else
					return CallFeedback::Cancel;
			}
			return CallFeedback::Cancel;
		}
		void DoDeleteOperation()
		{
			done = DeleteFileTreeWithCallback(request->src, dwErrCode, *this);
		}
		virtual ~DeleteOperationObject() {}
	} deleteObj(&request, clientSock);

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
		WaitForSingleObject(threadHandle, INFINITE);
		CloseHandle(threadHandle);

		Message msg;
		MessageWriteHelper writer;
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

bool ClientSocket::DealMoveFileOperationRequest(FileOperationRequest& request, SOCKET clientSock)
{
	class MoveOperationObject : DefaultCopyMoveOperationCallback
	{
	public:
		bool done;
		DWORD dwErrCode;
		FileOperationRequest* request;
		SOCKET clientSock;
		bool failed;
		MoveOperationObject(FileOperationRequest* _request, SOCKET _clientSock)
			: request(_request), dwErrCode(ERROR_SUCCESS),
			done(false), clientSock(_clientSock), failed(false) {
		}

		virtual CallFeedback DoNextNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory)
		{
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				u_long bytesAvailable = 0;
				int ret = ioctlsocket(clientSock, FIONREAD, &bytesAvailable);

				if (ret == 0 && bytesAvailable != 0)
				{
					Message msg;
					MessageReadHelper reader;
					if (!ReadAMessage(reader, msg, clientSock) ||
						msg.getTypeId() != Message::MessageTypeIds::MT_OperationAnswerType)
						return CallFeedback::Continue;

					OperationAnswer* answer = (OperationAnswer*)msg.getContentPtr();
					if (answer->operationAnswer != OperationAnswer::OperationAnswers::OA_Cancel &&
						answer->operationAnswer != OperationAnswer::OperationAnswers::OA_Failed)
						return CallFeedback::Continue;
					else
						return CallFeedback::Cancel;
				}
			}

			if (failed)
				return CallFeedback::Cancel;

			return CallFeedback::Continue;
		}

		virtual void DoneNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory)
		{
			DefaultCopyMoveOperationCallback::DoneNotice(pSourceFileName, pDestnationFileName, isCopy, isDirectory);
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				Message msg;
				MessageWriteHelper writer;
				FileOperationResponse response;
				response.basicInfo.directory = isDirectory;
				response.basicInfo.status = FileOperationResponse::FileOperationResponseStatus::FORS_Ok;
				response.sourceFileName = pSourceFileName;
				response.destnationFileName = pDestnationFileName;

				msg.setContentAndTypeId(response);

				if (!WriteAMessage(writer, msg, clientSock))
					failed = true;

				DelayAwhile();
			}
		}
		virtual CallFeedback FailedNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory, DWORD dwErrCode)
		{
			DefaultCopyMoveOperationCallback::FailedNotice(pSourceFileName, pDestnationFileName, isCopy, isDirectory, dwErrCode);
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				FileOperationResponse response;
				Message msg;
				MessageWriteHelper writer;
				MessageReadHelper reader;
				response.basicInfo.directory = isDirectory;
				response.basicInfo.status
					= FileOperationResponse::FileOperationResponseStatus::FORS_Failed |
					FileOperationResponse::FileOperationResponseStatus::FORS_CanRetry;
				response.sourceFileName = pSourceFileName;
				response.destnationFileName = pDestnationFileName;

				msg.setContentAndTypeId(response);

				if (!WriteAMessage(writer, msg, clientSock))
					return CallFeedback::Cancel;

				if (!ReadAMessage(reader, msg, clientSock) ||
					msg.getTypeId() != Message::MessageTypeIds::MT_OperationAnswerType)
					return CallFeedback::Cancel;

				OperationAnswer* answer = (OperationAnswer*)msg.getContentPtr();
				if (answer->operationAnswer == OperationAnswer::OperationAnswers::OA_Retry)
					return CallFeedback::Retry;
				else
					return CallFeedback::Cancel;
			}
			return CallFeedback::Cancel;
		}
		virtual CallFeedback RemoveSourceFailedNotice(LPCWSTR pSourceFileName, bool isDirectory, DWORD dwErrCode)
		{
			DefaultCopyMoveOperationCallback::RemoveSourceFailedNotice(pSourceFileName, isDirectory, dwErrCode);
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				FileOperationResponse response;
				Message msg;
				MessageWriteHelper writer;
				MessageReadHelper reader;
				response.basicInfo.directory = isDirectory;
				response.basicInfo.status =
					FileOperationResponse::FileOperationResponseStatus::FORS_CanRetry |
					FileOperationResponse::FileOperationResponseStatus::FORS_RemoveSource;
				response.sourceFileName = pSourceFileName;

				msg.setContentAndTypeId(response);

				if (!WriteAMessage(writer, msg, clientSock))
					return CallFeedback::Cancel;

				if (!ReadAMessage(reader, msg, clientSock) ||
					msg.getTypeId() != Message::MessageTypeIds::MT_OperationAnswerType)
					return CallFeedback::Cancel;

				OperationAnswer* answer = (OperationAnswer*)msg.getContentPtr();
				if (answer->operationAnswer == OperationAnswer::OperationAnswers::OA_Retry)
					return CallFeedback::Retry;
				else
					return CallFeedback::Cancel;
			}
			return CallFeedback::Cancel;
		}
		virtual bool ReWriteDestNotice(LPCWSTR pDestnationFileName, bool isDirectory, DWORD dwErrCode)
		{
			DefaultCopyMoveOperationCallback::ReWriteDestNotice(pDestnationFileName, isDirectory, dwErrCode);
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				FileOperationResponse response;
				Message msg;
				MessageWriteHelper writer;
				MessageReadHelper reader;
				response.basicInfo.directory = isDirectory;
				response.basicInfo.status =
					FileOperationResponse::FileOperationResponseStatus::FORS_CanRetry |
					FileOperationResponse::FileOperationResponseStatus::FORS_Rewrite;
				response.destnationFileName = pDestnationFileName;

				msg.setContentAndTypeId(response);

				if (!WriteAMessage(writer, msg, clientSock))
					return CallFeedback::Cancel;

				if (!ReadAMessage(reader, msg, clientSock) ||
					msg.getTypeId() != Message::MessageTypeIds::MT_OperationAnswerType)
					return false;

				OperationAnswer* answer = (OperationAnswer*)msg.getContentPtr();
				if (answer->operationAnswer == OperationAnswer::OperationAnswers::OA_Retry)
					return true;
				else
					return false;
			}
			return false;
		}
		void DoMoveOperation()
		{
			done = CopyMoveFileTreeWithCallback(request->src, request->dest, false, dwErrCode, *this);
		}
		virtual ~MoveOperationObject() {}
	} moveObj(&request, clientSock);

	auto funcObj = [](void* param) -> unsigned
		{
			MoveOperationObject* object = (MoveOperationObject*)param;
			object->DoMoveOperation();
			return 0;
		};

	HANDLE threadHandle = (HANDLE)_beginthreadex(NULL, 16 * 1024 * 1024
		, funcObj, &moveObj, 0, NULL);

	if (threadHandle != INVALID_HANDLE_VALUE && threadHandle != NULL)
	{
		WaitForSingleObject(threadHandle, INFINITE);
		CloseHandle(threadHandle);

		Message msg;
		MessageWriteHelper writer;
		OperationAnswer answer = {};
		answer.operationAnswer = moveObj.done
			? OperationAnswer::OperationAnswers::OA_Success
			: OperationAnswer::OperationAnswers::OA_Failed;

		msg.setContentAndTypeId(answer);

		if (!WriteAMessage(writer, msg, clientSock))
			return false;

		return moveObj.dwErrCode == ERROR_SUCCESS ||
			moveObj.dwErrCode == ERROR_CANCELLED;
	}
	return true;
}

bool ClientSocket::DealCopyFileOperationRequest(FileOperationRequest& request, SOCKET clientSock)
{
	class CopyOperationObject : DefaultCopyMoveOperationCallback
	{
	public:
		bool done;
		DWORD dwErrCode;
		FileOperationRequest* request;
		SOCKET clientSock;
		bool failed;
		CopyOperationObject(FileOperationRequest* _request, SOCKET _clientSock)
			: request(_request), dwErrCode(ERROR_SUCCESS),
			done(false), clientSock(_clientSock), failed(false) {
		}

		virtual CallFeedback DoNextNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory)
		{
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				u_long bytesAvailable = 0;
				int ret = ioctlsocket(clientSock, FIONREAD, &bytesAvailable);

				if (ret == 0 && bytesAvailable != 0)
				{
					Message msg;
					MessageReadHelper reader;
					if (!ReadAMessage(reader, msg, clientSock) ||
						msg.getTypeId() != Message::MessageTypeIds::MT_OperationAnswerType)
						return CallFeedback::Continue;

					OperationAnswer* answer = (OperationAnswer*)msg.getContentPtr();
					if (answer->operationAnswer != OperationAnswer::OperationAnswers::OA_Cancel &&
						answer->operationAnswer != OperationAnswer::OperationAnswers::OA_Failed)
						return CallFeedback::Continue;
					else
						return CallFeedback::Cancel;
				}
			}

			if (failed)
				return CallFeedback::Cancel;

			return CallFeedback::Continue;
		}

		virtual void DoneNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory)
		{
			DefaultCopyMoveOperationCallback::DoneNotice(pSourceFileName, pDestnationFileName, isCopy, isDirectory);
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				Message msg;
				MessageWriteHelper writer;
				FileOperationResponse response;
				response.basicInfo.directory = isDirectory;
				response.basicInfo.status = FileOperationResponse::FileOperationResponseStatus::FORS_Ok;
				response.sourceFileName = pSourceFileName;
				response.destnationFileName = pDestnationFileName;

				msg.setContentAndTypeId(response);

				if (!WriteAMessage(writer, msg, clientSock))
					failed = true;

				DelayAwhile();
			}
		}
		virtual CallFeedback FailedNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory, DWORD dwErrCode)
		{
			DefaultCopyMoveOperationCallback::FailedNotice(pSourceFileName, pDestnationFileName, isCopy, isDirectory, dwErrCode);
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				FileOperationResponse response;
				Message msg;
				MessageWriteHelper writer;
				MessageReadHelper reader;
				response.basicInfo.directory = isDirectory;
				response.basicInfo.status
					= FileOperationResponse::FileOperationResponseStatus::FORS_Failed |
					FileOperationResponse::FileOperationResponseStatus::FORS_CanRetry;
				response.sourceFileName = pSourceFileName;
				response.destnationFileName = pDestnationFileName;

				msg.setContentAndTypeId(response);

				if (!WriteAMessage(writer, msg, clientSock))
					return CallFeedback::Cancel;

				if (!ReadAMessage(reader, msg, clientSock) ||
					msg.getTypeId() != Message::MessageTypeIds::MT_OperationAnswerType)
					return CallFeedback::Cancel;

				OperationAnswer* answer = (OperationAnswer*)msg.getContentPtr();
				if (answer->operationAnswer == OperationAnswer::OperationAnswers::OA_Retry)
					return CallFeedback::Retry;
				else
					return CallFeedback::Cancel;
			}
			return CallFeedback::Cancel;
		}
		virtual CallFeedback RemoveSourceFailedNotice(LPCWSTR pSourceFileName, bool isDirectory, DWORD dwErrCode)
		{
			DefaultCopyMoveOperationCallback::RemoveSourceFailedNotice(pSourceFileName, isDirectory, dwErrCode);
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				FileOperationResponse response;
				Message msg;
				MessageWriteHelper writer;
				MessageReadHelper reader;
				response.basicInfo.directory = isDirectory;
				response.basicInfo.status =
					FileOperationResponse::FileOperationResponseStatus::FORS_CanRetry |
					FileOperationResponse::FileOperationResponseStatus::FORS_RemoveSource;
				response.sourceFileName = pSourceFileName;

				msg.setContentAndTypeId(response);

				if (!WriteAMessage(writer, msg, clientSock))
					return CallFeedback::Cancel;

				if (!ReadAMessage(reader, msg, clientSock) ||
					msg.getTypeId() != Message::MessageTypeIds::MT_OperationAnswerType)
					return CallFeedback::Cancel;

				OperationAnswer* answer = (OperationAnswer*)msg.getContentPtr();
				if (answer->operationAnswer == OperationAnswer::OperationAnswers::OA_Retry)
					return CallFeedback::Retry;
				else
					return CallFeedback::Cancel;
			}
			return CallFeedback::Cancel;
		}
		virtual bool ReWriteDestNotice(LPCWSTR pDestnationFileName, bool isDirectory, DWORD dwErrCode)
		{
			DefaultCopyMoveOperationCallback::ReWriteDestNotice(pDestnationFileName, isDirectory, dwErrCode);
			if (request->verb.flags & FileOperationRequest::FileOperationFlags::FOF_ShowProgess)
			{
				FileOperationResponse response;
				Message msg;
				MessageWriteHelper writer;
				MessageReadHelper reader;
				response.basicInfo.directory = isDirectory;
				response.basicInfo.status =
					FileOperationResponse::FileOperationResponseStatus::FORS_CanRetry |
					FileOperationResponse::FileOperationResponseStatus::FORS_Rewrite;
				response.destnationFileName = pDestnationFileName;

				msg.setContentAndTypeId(response);

				if (!WriteAMessage(writer, msg, clientSock))
					return CallFeedback::Cancel;

				if (!ReadAMessage(reader, msg, clientSock) ||
					msg.getTypeId() != Message::MessageTypeIds::MT_OperationAnswerType)
					return false;

				OperationAnswer* answer = (OperationAnswer*)msg.getContentPtr();
				if (answer->operationAnswer == OperationAnswer::OperationAnswers::OA_Retry)
					return true;
				else
					return false;
			}
			return false;
		}
		void DoMoveOperation()
		{
			done = CopyMoveFileTreeWithCallback(request->src, request->dest, true, dwErrCode, *this);
		}
		virtual ~CopyOperationObject() {}
	} copyObj(&request, clientSock);

	auto funcObj = [](void* param) -> unsigned
		{
			CopyOperationObject* object = (CopyOperationObject*)param;
			object->DoMoveOperation();
			return 0;
		};

	HANDLE threadHandle = (HANDLE)_beginthreadex(NULL, 16 * 1024 * 1024
		, funcObj, &copyObj, 0, NULL);

	if (threadHandle != INVALID_HANDLE_VALUE && threadHandle != NULL)
	{
		WaitForSingleObject(threadHandle, INFINITE);
		CloseHandle(threadHandle);

		Message msg;
		MessageWriteHelper writer;
		OperationAnswer answer = {};
		answer.operationAnswer = copyObj.done
			? OperationAnswer::OperationAnswers::OA_Success
			: OperationAnswer::OperationAnswers::OA_Failed;

		msg.setContentAndTypeId(answer);

		if (!WriteAMessage(writer, msg, clientSock))
			return false;

		return copyObj.dwErrCode == ERROR_SUCCESS ||
			copyObj.dwErrCode == ERROR_CANCELLED;
	}
	return true;
}

bool ClientSocket::DealRenameFileOperationRequest(FileOperationRequest& request, SOCKET clientSock)
{
	if (request.verb.operation != FileOperationRequest::FileOperations::FO_Rename)
		return false;

	Message msg;
	MessageWriteHelper writer;
	OperationAnswer answer = {};

	BOOL ok = _wrename(request.src.c_str(), request.dest.c_str()) == 0;

	if (ok)
	{
		answer.operationAnswer = OperationAnswer::OperationAnswers::OA_Success;
	}
	else
	{
		answer.operationAnswer = OperationAnswer::OperationAnswers::OA_Failed;
		answer.win32ErrCode = GetLastError();
	}

	msg.setContentAndTypeId(answer);

	if (!WriteAMessage(writer, msg, clientSock))
		return false;

	return true;
}

bool ClientSocket::DealDownloadFileOperationRequest(FileOperationRequest& request, SOCKET clientSock)
{
	DWORD dwErrCode = 0;
	return SendFileTree(request.src, dwErrCode, clientSock);
}

bool ClientSocket::DealUploadFileOperationRequest(FileOperationRequest& request, SOCKET clientSock)
{
	DWORD dwErrCode = 0;
	return ReceiveFileTree(request.dest, dwErrCode, clientSock);
}

bool ClientSocket::DealCreateFileOperationRequest(FileOperationRequest& request, SOCKET clientSock)
{
	Message msg;
	MessageWriteHelper writer;
	OperationAnswer answer = {};

	if (request.verb.fileType == FileOperationRequest::FileTypes::FT_Directory)
	{
		BOOL ok = CreateDirectoryW(request.dest.c_str(), NULL);

		if (ok)
		{
			answer.operationAnswer = OperationAnswer::OperationAnswers::OA_Success;
		}
		else
		{
			answer.operationAnswer = OperationAnswer::OperationAnswers::OA_Failed;
			answer.win32ErrCode = GetLastError();
		}
	}
	else if (request.verb.fileType == FileOperationRequest::FileTypes::FT_SingleFile)
	{
		HANDLE hFile = CreateFileW(request.dest.c_str(), FILE_ALL_ACCESS, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

		if (hFile != INVALID_HANDLE_VALUE)
		{
			answer.operationAnswer = OperationAnswer::OperationAnswers::OA_Success;
			CloseHandle(hFile);
		}
		else
		{
			answer.operationAnswer = OperationAnswer::OperationAnswers::OA_Failed;
			answer.win32ErrCode = GetLastError();
		}
	}
	else
	{
		answer.operationAnswer = OperationAnswer::OperationAnswers::OA_Failed;
		answer.win32ErrCode = ERROR_UNSUPPORTED_TYPE;
	}


	msg.setContentAndTypeId(answer);

	if (!WriteAMessage(writer, msg, clientSock))
		return false;

	return true;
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
	case FileOperationRequest::FileOperations::FO_Move:
	{
		return DealMoveFileOperationRequest(request, clientSock);
	}
	case FileOperationRequest::FileOperations::FO_Copy:
	{
		return DealCopyFileOperationRequest(request, clientSock);
	}
	case FileOperationRequest::FileOperations::FO_Rename:
	{
		return DealRenameFileOperationRequest(request, clientSock);
	}
	case FileOperationRequest::FileOperations::FO_Upload:
	{
		return DealUploadFileOperationRequest(request, clientSock);
	}
	case FileOperationRequest::FileOperations::FO_Download:
	{
		return DealDownloadFileOperationRequest(request, clientSock);
	}
	case FileOperationRequest::FileOperations::FO_Create:
	{
		return DealCreateFileOperationRequest(request, clientSock);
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
		struct SyncInfo
		{
			LONG exitThread;
			SOCKET clientSock;
		};

		auto sendImageThreadEntry = [](LPVOID pParam) -> unsigned
			{
				SyncInfo* pInfo = (SyncInfo*)pParam;
				MessageWriteHelper writer;
				Message msg;

				while (!InterlockedCompareExchange(&pInfo->exitThread, 0, 0))
				{
					LARGE_INTEGER frequency = {};
					LARGE_INTEGER start = {};
					LARGE_INTEGER end = {};

					QueryPerformanceFrequency(&frequency);
					QueryPerformanceCounter(&start);

					ScreenImageTransHelper::fillMessageWithImage(msg,
						ScreenCapture::getInstance());

					QueryPerformanceCounter(&end);

					printf("Image restore time used %llu ms\n", (end.QuadPart - start.QuadPart) * 1000 / frequency.QuadPart);

					if (!WriteAMessage(writer, msg, pInfo->clientSock))
						break;

					Sleep(0);
				}

				return 0;
			};

		SyncInfo syncInfo = {};

		syncInfo.exitThread = 0;
		syncInfo.clientSock = clientSock;

		HANDLE hThread = (HANDLE)_beginthreadex(NULL, 0, sendImageThreadEntry, &syncInfo, 0, NULL);

		if (hThread != NULL)
		{
			MessageReadHelper reader;
			Message recvMsg;

			while (true)
			{
				if (ReadAMessage(reader, recvMsg, clientSock))
				{
					switch (recvMsg.getTypeId())
					{
					case Message::MessageTypeIds::MT_CursorPosType:
					{
						CursorPos* pPos = (CursorPos*)recvMsg.getContentPtr();
						SetCursorPos(pPos->x, pPos->y);
						break;
					}
					case Message::MessageTypeIds::MT_MouseButtonInfo:
					{
						MouseButtonInfo* pInfo = (MouseButtonInfo*)recvMsg.getContentPtr();
						
						INPUT input = {};
						input.type = INPUT_MOUSE;
						input.mi.dwFlags = (pInfo->lButtonUp ? MOUSEEVENTF_LEFTUP : 0) |
							(pInfo->lButtonDown ? MOUSEEVENTF_LEFTDOWN : 0) |
							(pInfo->mButtonUp ? MOUSEEVENTF_MIDDLEUP : 0) |
							(pInfo->mButtonDown ? MOUSEEVENTF_MIDDLEDOWN : 0) |
							(pInfo->rButtonUp ? MOUSEEVENTF_RIGHTUP : 0) |
							(pInfo->rButtonDown ? MOUSEEVENTF_RIGHTDOWN : 0);

						SendInput(1, &input, sizeof input);

						if (pInfo->lButtonDbClick)
						{
							INPUT inputs[2] = {};

							inputs[0].type = INPUT_MOUSE;
							inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;

							inputs[1].type = INPUT_MOUSE;
							inputs[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;

							SendInput(2, inputs, sizeof inputs[0]);

							SendInput(2, inputs, sizeof inputs[0]);
						}

						if (pInfo->mButtonDbClick)
						{
							INPUT inputs[2] = {};

							inputs[0].type = INPUT_MOUSE;
							inputs[0].mi.dwFlags = MOUSEEVENTF_MIDDLEDOWN;

							inputs[1].type = INPUT_MOUSE;
							inputs[1].mi.dwFlags = MOUSEEVENTF_MIDDLEUP;

							SendInput(2, inputs, sizeof inputs[0]);

							SendInput(2, inputs, sizeof inputs[0]);
						}

						if (pInfo->rButtonDbClick)
						{
							INPUT inputs[2] = {};

							inputs[0].type = INPUT_MOUSE;
							inputs[0].mi.dwFlags = MOUSEEVENTF_RIGHTDOWN;

							inputs[1].type = INPUT_MOUSE;
							inputs[1].mi.dwFlags = MOUSEEVENTF_RIGHTUP;

							SendInput(2, inputs, sizeof inputs[0]);

							SendInput(2, inputs, sizeof inputs[0]);
						}
						
						break;
					}
					case Message::MessageTypeIds::MT_CharInputInfo:
					{
						CharInputInfo* pInfo = (CharInputInfo*)recvMsg.getContentPtr();
						
						INPUT input = {};
						input.type = INPUT_KEYBOARD;
						input.ki.wScan = pInfo->_char;
						input.ki.dwFlags = KEYEVENTF_UNICODE;

						for (unsigned index = 0; index < pInfo->count;++index)
							SendInput(1, &input, sizeof input);

						break;
					}
					case Message::MessageTypeIds::MT_VirtualKeyInfo:
					{
						VirtualKeyInfo* pInfo = (VirtualKeyInfo*)recvMsg.getContentPtr();

						INPUT input = {};
						input.type = INPUT_KEYBOARD;
						input.ki.wVk = pInfo->vkCode;
						input.ki.dwFlags = pInfo->isKeyUp ? KEYEVENTF_KEYUP : 0;

						for (unsigned index = 0; index < pInfo->count;++index)
							SendInput(1, &input, sizeof input);

						break;
					}
					default:
						continue;
					}
				}
				else
				{
					InterlockedCompareExchange(&syncInfo.exitThread, 0, 1);
					break;
				}
			}

			WaitForSingleObject(hThread, INFINITE);

			CloseHandle(hThread);
		}

		

		ReleaseMutex(hLockMutex);
	}

	closesocket(clientSock);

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
		dbgprintf("kernel version = %d,%d\n", kernelInfo.kernelMajorVer, kernelInfo.kernelMinorVer);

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