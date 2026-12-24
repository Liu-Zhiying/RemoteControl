#include "FileOperations.h"
#include "dbgprint.h"
#include "Utils.h"
#include <vector>
#include <string.h>
#include <algorithm>

CallFeedback DefaultDeleteOperationCallback::DoNextNotice(LPCWSTR pFileName, bool isDirectory)
{
	dbgwprintf(L"Start Delete item %s!\n", pFileName);
	return CallFeedback::Continue;
}
void DefaultDeleteOperationCallback::DoneNotice(LPCWSTR pFileName, bool isDirectory)
{
	dbgwprintf(L"Delete item %s finished!\n", pFileName);
}
CallFeedback DefaultDeleteOperationCallback::FailedNotice(LPCWSTR pFileName, bool isDirectory, DWORD dwErrCode)
{
	dbgwprintf(L"Delete item %s failed, err code = %u!\n", pFileName, dwErrCode);
	return CallFeedback::Cancel;
}

CallFeedback DefaultCopyMoveOperationCallback::DoNextNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory)
{
	dbgwprintf(L"Start %s item %s to %s\n", isCopy ? L"copy" : L"move", pSourceFileName, pDestnationFileName);
	return CallFeedback::Continue;
}
void DefaultCopyMoveOperationCallback::DoneNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory)
{
	dbgwprintf(L"%s item %s to %s finished!\n", isCopy ? L"Copy" : L"Move", pSourceFileName, pDestnationFileName);
}
CallFeedback DefaultCopyMoveOperationCallback::FailedNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory, DWORD dwErrCode)
{
	dbgwprintf(L"%s item %s to %s failed, err code = %u!\n", isCopy ? L"Copy" : L"Move", pSourceFileName, pDestnationFileName, dwErrCode);
	return CallFeedback::Cancel;
}
CallFeedback DefaultCopyMoveOperationCallback::RemoveSourceFailedNotice(LPCWSTR pSourceFileName, bool isDirectory, DWORD dwErrCode)
{
	dbgwprintf(L"Delete source item %s failed, err code = %u!\n", pSourceFileName, dwErrCode);
	return CallFeedback::Cancel;
}
bool DefaultCopyMoveOperationCallback::ReWriteDestNotice(LPCWSTR pDestnationFileName, bool isDirectory, DWORD dwErrCode)
{
	dbgwprintf(L"Rewrite dest item %s?\n", pDestnationFileName);
	return false;
}

CallFeedback DefaultFileNetTransOperationCallback::DoNextNotice(LPCWSTR filename, bool isSend, bool isDirectory)
{
	dbgwprintf(L"Start %s %s %s\n", isSend ? L"sending" : L"receiving", isDirectory ? L"directory" : L"file", filename);
	return CallFeedback::Continue;
}

void DefaultFileNetTransOperationCallback::DoneNotice(LPCWSTR filename, UINT64 startIndex, UINT64 size, UINT64 fileSize, bool isSend, bool isDirectory)
{
	if (isDirectory)
	{
		dbgwprintf(L"Directory %s %s\n", filename, isSend ? L"sent" : L"received");
	}
	else
	{
		dbgwprintf(L"File %s. size = %llu %llu/%llu bytes %s\n", filename, size, startIndex, fileSize, isSend ? L"sent" : L"received");
	}
}

CallFeedback DefaultFileNetTransOperationCallback::FailedNotice(LPCWSTR filename, UINT64 startIndex, UINT64 size, UINT64 fileSize, bool isSend, bool isDirectory, DWORD dwErrCode)
{
	if (isDirectory)
	{
		dbgwprintf(L"Directory %s %s failed\n", filename, isSend ? L"send" : L"receive");
	}
	else
	{
		dbgwprintf(L"File %s. size = %llu %llu/%llu bytes %s failed\n", filename, size, startIndex, fileSize, isSend ? L"send" : L"receive");
	}
	return CallFeedback::Cancel;
}

void DefaultFileNetTransOperationCallback::OtherMessageReceive(Message& message)
{
}

DefaultDeleteOperationCallback defaultDeleteCallbackObj;

DefaultCopyMoveOperationCallback defaultMoveCopyCallbackObj;

DefaultFileNetTransOperationCallback defaultFileNetTransOperationCallbackObj;

//获取基础路径（不包括文件名的路径），结尾没有\\

static std::wstring GetBasePath(const std::wstring& path)
{
	std::wstring result = path;
	if (result.back() == L'\\')
		result.pop_back();

	size_t off = result.find_last_of(L'\\');

	if (off != std::wstring::npos)
		result = result.substr(0, off);

	return result;
}

std::wstring GetMountedPartitionLetters()
{
	std::wstring result;
	DWORD driveNameLen = GetLogicalDriveStringsW(0, NULL) + 1;
	WCHAR* szBuffer = new WCHAR[driveNameLen];
	GetLogicalDriveStringsW(driveNameLen, szBuffer);
	for (DWORD i = 0; i < driveNameLen; i++)
	{
		if (szBuffer[i] > 127)
			continue;
		if (std::isalpha(szBuffer[i]))
			result += szBuffer[i];
		if (szBuffer[i] == L':')
			result += L';';
	}
	delete[] szBuffer;
	return result;
}

bool ListSubItems(LPCWSTR lpszwPath, std::list<FileInfo>& infos, DWORD& dwErrCode)
{
	WIN32_FIND_DATAW data = {};
	FileInfo fileInfo = {};
	SYSTEMTIME time = {};

	dbgwprintf(L"List %s\n", lpszwPath);

	HANDLE listHnadler = FindFirstFileExW(lpszwPath, FindExInfoBasic, &data, FindExSearchNameMatch, NULL, FIND_FIRST_EX_CASE_SENSITIVE);
	dwErrCode = GetLastError();
	if (listHnadler == INVALID_HANDLE_VALUE)
		return false;
	do
	{
		dwErrCode = GetLastError();
		if (!wcscmp(data.cFileName, L"..") || !wcscmp(data.cFileName, L"."))
			continue;

		memcpy(fileInfo.cFileName, data.cFileName, sizeof fileInfo.cFileName);

		fileInfo.dwFileAttributes = data.dwFileAttributes;

		fileInfo.nFileSizeHigh = data.nFileSizeHigh;
		fileInfo.nFileSizeLow = data.nFileSizeLow;

		FileTimeToSystemTime(&data.ftCreationTime, &time);
		FROM_SYSTIME(time, fileInfo.creationTime);
		FileTimeToSystemTime(&data.ftLastWriteTime, &time);
		FROM_SYSTIME(time, fileInfo.lastWriteTime);
		FileTimeToSystemTime(&data.ftLastAccessTime, &time);
		FROM_SYSTIME(time, fileInfo.lastAccessTime);

		infos.push_back(fileInfo);

	} while (FindNextFileW(listHnadler, &data));
	dwErrCode = GetLastError();
	FindClose(listHnadler);
	if (GetLastError() == ERROR_NO_MORE_FILES)
		return true;
	else
		return false;
}

bool DeleteFileTreeWithCallbackImpl(std::wstring root, DWORD& dwErrCode, IDeleteOperationCallback& callback)
{
	WIN32_FIND_DATAW data = {};
	CallFeedback feedback = {};
	BOOL deleteResult = TRUE;

	if (root.back() == '\\')
		root.pop_back();

	std::wstring search = root + L"\\*";

	HANDLE listHnadler = FindFirstFileExW(search.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, NULL, FIND_FIRST_EX_CASE_SENSITIVE);

	dwErrCode = GetLastError();

	if (listHnadler == INVALID_HANDLE_VALUE)
		return false;

	do
	{
		if (!wcscmp(data.cFileName, L"..") || !wcscmp(data.cFileName, L"."))
			continue;

		std::wstring fullName = root + L"\\" + data.cFileName;

		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			if (!DeleteFileTreeWithCallbackImpl(fullName, dwErrCode, callback))
			{
				deleteResult = FALSE;
				break;
			}
		}
		else
		{
			while (true)
			{
				feedback = callback.DoNextNotice(fullName.c_str(), false);
				if (feedback != CallFeedback::Continue)
				{
					deleteResult = FALSE;
					break;
				}

				deleteResult = DeleteFileW(fullName.c_str());
				dwErrCode = GetLastError();

				if (deleteResult || dwErrCode == ERROR_FILE_NOT_FOUND)
				{
					deleteResult = TRUE;
					callback.DoneNotice(fullName.c_str(), false);
					break;
				}
				else
				{
					feedback = callback.FailedNotice(fullName.c_str(), false, dwErrCode);
					if (feedback != CallFeedback::Retry)
					{
						deleteResult = FALSE;
						break;
					}
					else
					{
						deleteResult = TRUE;
					}
				}
			}

			if (!deleteResult)
				break;
		}

	} while (FindNextFileW(listHnadler, &data));

	FindClose(listHnadler);

	if (!deleteResult)
		return false;

	while (true)
	{
		feedback = callback.DoNextNotice(root.c_str(), true);
		if (feedback != CallFeedback::Continue)
		{
			deleteResult = FALSE;
			dwErrCode = ERROR_CANCELLED;
			break;
		}
		deleteResult = RemoveDirectoryW(root.c_str());
		dwErrCode = GetLastError();
		if (deleteResult || dwErrCode == ERROR_FILE_NOT_FOUND)
		{
			callback.DoneNotice(root.c_str(), true);
			break;
		}
		else if (callback.FailedNotice(root.c_str(), false, dwErrCode)
			!= CallFeedback::Retry)
		{
			break;
		}
	}

	return deleteResult;
}

bool DeleteFileTreeWithCallback(std::wstring root, DWORD& dwErrCode, IDeleteOperationCallback& callback)
{
	if (!(GetFileAttributesW(root.c_str()) & FILE_ATTRIBUTE_DIRECTORY))
	{
		CallFeedback feedback = {};
		BOOL deleteResult = TRUE;

		while (true)
		{
			feedback = callback.DoNextNotice(root.c_str(), false);
			if (feedback != CallFeedback::Continue)
			{
				deleteResult = FALSE;
				break;
			}

			deleteResult = DeleteFileW(root.c_str());
			dwErrCode = GetLastError();

			if (deleteResult || dwErrCode == ERROR_FILE_NOT_FOUND)
			{
				deleteResult = TRUE;
				callback.DoneNotice(root.c_str(), false);
				break;
			}
			else
			{
				feedback = callback.FailedNotice(root.c_str(), false, dwErrCode);
				if (feedback != CallFeedback::Retry)
				{
					deleteResult = FALSE;
					break;
				}
				else
				{
					deleteResult = TRUE;
				}
			}
		}

		return deleteResult;
	}

	if (root.size() > 0 && root.back() != L'\\')
		root.push_back('\\');

	return DeleteFileTreeWithCallbackImpl(root, dwErrCode, callback);
}

bool DeleteFileTreeWithCallback(std::wstring root, DWORD& dwErrCode)
{
	return DeleteFileTreeWithCallback(root, dwErrCode, defaultDeleteCallbackObj);
}

bool DeleteFileTreeWithCallback(std::wstring root)
{
	DWORD dwErrCode;
	return DeleteFileTreeWithCallback(root, dwErrCode, defaultDeleteCallbackObj);
}

bool CopyMoveFileTreeWithCallbackImpl(std::wstring sourceRoot, std::wstring DestRoot, bool isCopy, DWORD& dwErrCode, ICopyMoveOperationCallback& callback)
{
	WIN32_FIND_DATAW data = {};
	CallFeedback feedback = {};
	BOOL operationResult = TRUE;

	if (sourceRoot.back() == '\\')
		sourceRoot.pop_back();
	if (DestRoot.back() == '\\')
		DestRoot.pop_back();

	DWORD attr = GetFileAttributesW(DestRoot.c_str());
	if (attr == INVALID_FILE_ATTRIBUTES || (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)))
	{
		while (true)
		{
			feedback = callback.DoNextNotice(sourceRoot.c_str(), DestRoot.c_str(), isCopy, true);
			if (feedback != CallFeedback::Continue)
			{
				operationResult = FALSE;
				break;
			}

			operationResult = CreateDirectoryW(DestRoot.c_str(), NULL);
			dwErrCode = GetLastError();

			if (!operationResult)
			{
				feedback = callback.FailedNotice(sourceRoot.c_str(), DestRoot.c_str(), isCopy, true, dwErrCode);
				if (feedback != CallFeedback::Retry)
				{
					operationResult = FALSE;
					break;
				}
				else
				{
					operationResult = TRUE;
				}
			}
			else
			{
				callback.DoneNotice(sourceRoot.c_str(), DestRoot.c_str(), isCopy, true);
				break;
			}
		}

		if (!operationResult)
			return false;
	}

	std::wstring search = sourceRoot + L"\\*";

	HANDLE listHnadler = FindFirstFileExW(search.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, NULL, FIND_FIRST_EX_CASE_SENSITIVE);

	dwErrCode = GetLastError();

	if (listHnadler == INVALID_HANDLE_VALUE)
		return false;

	do
	{
		if (!wcscmp(data.cFileName, L"..") || !wcscmp(data.cFileName, L"."))
			continue;

		std::wstring sourceFullName = sourceRoot + L"\\" + data.cFileName;
		std::wstring destFullName = DestRoot + L'\\' + data.cFileName;

		if (sourceFullName == DestRoot)
			continue;

		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			if (!CopyMoveFileTreeWithCallbackImpl(sourceFullName, destFullName, isCopy, dwErrCode, callback))
			{
				operationResult = FALSE;
				break;
			}
		}
		else
		{
			while (true)
			{
				feedback = callback.DoNextNotice(sourceFullName.c_str(), destFullName.c_str(), isCopy, false);
				if (feedback != CallFeedback::Continue)
				{
					operationResult = FALSE;
					break;
				}

				BOOL rewriteFile = FALSE;

				DWORD attr = GetFileAttributesW(destFullName.c_str());
				if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY))
				{
					rewriteFile = callback.ReWriteDestNotice(destFullName.c_str(), false, dwErrCode);
					if (!rewriteFile)
						break;
				}

				operationResult = CopyFileW(sourceFullName.c_str(), destFullName.c_str(), !rewriteFile);
				dwErrCode = GetLastError();

				if (!operationResult)
				{
					feedback = callback.FailedNotice(sourceFullName.c_str(), destFullName.c_str(), isCopy, false, dwErrCode);
					if (feedback != CallFeedback::Retry)
					{
						operationResult = FALSE;
						break;
					}
					else
					{
						operationResult = TRUE;
					}
				}
				else
				{
					callback.DoneNotice(sourceFullName.c_str(), destFullName.c_str(), isCopy, false);
					break;
				}
			}

			if (!operationResult)
				break;

			if (!isCopy)
			{
				while (true)
				{
					BOOL ok = DeleteFileW(sourceFullName.c_str());
					dwErrCode = GetLastError();

					if (ok || dwErrCode == ERROR_FILE_NOT_FOUND)
					{
						break;
					}
					else
					{
						feedback = callback.RemoveSourceFailedNotice(sourceFullName.c_str(), false, dwErrCode);
						if (feedback != CallFeedback::Retry)
							break;
					}
				}
			}

			dwErrCode = ERROR_SUCCESS;
		}

	} while (FindNextFileW(listHnadler, &data));

	FindClose(listHnadler);

	if (!operationResult)
		return false;

	if (!isCopy)
	{
		while (true)
		{
			BOOL ok = RemoveDirectoryW(sourceRoot.c_str());
			dwErrCode = GetLastError();

			if (ok || dwErrCode == ERROR_FILE_NOT_FOUND)
			{
				break;
			}
			else
			{
				feedback = callback.RemoveSourceFailedNotice(sourceRoot.c_str(), true, dwErrCode);
				if (feedback != CallFeedback::Retry)
					break;
			}
		}
	}

	return operationResult;
}

bool CopyMoveFileTreeWithCallback(std::wstring sourceRoot, std::wstring DestRoot, bool isCopy, DWORD& dwErrCode, ICopyMoveOperationCallback& callback)
{
	if (!(GetFileAttributesW(sourceRoot.c_str()) & FILE_ATTRIBUTE_DIRECTORY))
	{
		if (sourceRoot.back() == L'\\')
			sourceRoot.pop_back();
		if (DestRoot.back() == '\\')
			DestRoot.pop_back();

		std::wstring sourceRootBase = GetBasePath(sourceRoot);
		std::wstring destRootBase = GetBasePath(DestRoot);

		std::wstring sourceName = sourceRoot.substr(sourceRootBase.size(), sourceRoot.size() - sourceRootBase.size());
		std::wstring destName = DestRoot.substr(destRootBase.size(), DestRoot.size() - destRootBase.size());

		if (sourceRootBase == destRootBase)
		{
			if (destName.size() != 0 && sourceName.front() == L'\\')
				sourceName.erase(sourceName.begin());

			if (destName.size() != 0 && destName.front() == L'\\')
				destName.erase(destName.begin());

			if (destName == sourceName)
				return true;
		}

		DestRoot += L'\\' + sourceName;

		CallFeedback feedback = {};
		BOOL operationResult = TRUE;

		while (true)
		{
			feedback = callback.DoNextNotice(sourceRoot.c_str(), DestRoot.c_str(), isCopy, false);
			if (feedback != CallFeedback::Continue)
			{
				operationResult = FALSE;
				break;
			}

			BOOL rewriteFile = FALSE;

			DWORD attr = GetFileAttributesW(DestRoot.c_str());
			if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY))
			{
				rewriteFile = callback.ReWriteDestNotice(DestRoot.c_str(), false, dwErrCode);
				if (!rewriteFile)
					break;
			}

			operationResult = CopyFileW(sourceRoot.c_str(), DestRoot.c_str(), !rewriteFile);
			dwErrCode = GetLastError();

			if (!operationResult)
			{
				feedback = callback.FailedNotice(sourceRoot.c_str(), DestRoot.c_str(), isCopy, false, dwErrCode);
				if (feedback != CallFeedback::Retry)
				{
					operationResult = FALSE;
					break;
				}
				else
				{
					operationResult = TRUE;
				}
			}
			else
			{
				break;
			}
		}

		if (!isCopy)
		{
			while (true)
			{
				BOOL ok = DeleteFileW(sourceRoot.c_str());
				dwErrCode = GetLastError();

				if (ok || dwErrCode == ERROR_FILE_NOT_FOUND)
				{
					break;
				}
				else
				{
					feedback = callback.RemoveSourceFailedNotice(sourceRoot.c_str(), false, dwErrCode);
					if (feedback != CallFeedback::Retry)
						break;
				}
			}
		}

		return operationResult;
	}
	else
	{
		if (sourceRoot.back() == L'\\')
			sourceRoot.pop_back();
		if (DestRoot.back() == '\\')
			DestRoot.pop_back();

		std::wstring sourceRootBase = GetBasePath(sourceRoot);
		std::wstring destRootBase = GetBasePath(DestRoot);

		std::wstring sourceName = sourceRoot.substr(sourceRootBase.size(), sourceRoot.size() - sourceRootBase.size());
		std::wstring destName = DestRoot.substr(destRootBase.size(), DestRoot.size() - destRootBase.size());

		DestRoot += L"\\" + sourceName;

		return CopyMoveFileTreeWithCallbackImpl(sourceRoot, DestRoot, isCopy, dwErrCode, callback);
	}
}

bool CopyMoveFileTreeWithCallback(std::wstring sourceRoot, std::wstring DestRoot, bool isCopy, DWORD& dwErrCode)
{
	return CopyMoveFileTreeWithCallback(sourceRoot, DestRoot, isCopy, dwErrCode, defaultMoveCopyCallbackObj);
}

bool CopyMoveFileTreeWithCallback(std::wstring sourceRoot, std::wstring DestRoot, bool isCopy)
{
	DWORD dwErrCode;
	return CopyMoveFileTreeWithCallback(sourceRoot, DestRoot, isCopy, dwErrCode);
}

bool SendItem(const std::wstring& itemRootPath, const std::wstring& itemSubPath, DWORD& dwErrCode, SOCKET socket, IFileNetTransOperationCallback* callback)
{
	std::wstring itemPath = itemSubPath.empty() ? itemRootPath : (itemRootPath + L"\\" + itemSubPath);

	if (!(GetFileAttributesW(itemPath.c_str()) & FILE_ATTRIBUTE_DIRECTORY))
	{
		constexpr ULONG_PTR BUFFER_SIZE = 16 * 1024; // 16 KB buffer size

		if (callback->DoNextNotice(itemPath.c_str(), true, false) != CallFeedback::Continue)
			return false;

		HANDLE hFile = INVALID_HANDLE_VALUE;
		DWORD fileSizeHigh = 0;
		DWORD fileSizeLow = 0;

		while (true)
		{
			hFile = CreateFileW(itemPath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

			dwErrCode = GetLastError();

			if (hFile == INVALID_HANDLE_VALUE)
			{
				if (callback->FailedNotice(itemPath.c_str(), 0, 0, 0, true, false, dwErrCode) == CallFeedback::Retry)
					continue;
				else
					return false;
			}

			fileSizeLow = GetFileSize(hFile, &fileSizeHigh);

			dwErrCode = GetLastError();

			if (dwErrCode != ERROR_SUCCESS)
			{
				CloseHandle(hFile);
				
				if (callback->FailedNotice(itemPath.c_str(), 0, 0, 0, true, false, dwErrCode) == CallFeedback::Retry)
					continue;
				else
					return false;
			}

			break;
		}

		ULONGLONG byteSentTotal = 0;
		ULONGLONG fileSize = ((ULONGLONG)fileSizeHigh << 32) | fileSizeLow;

		FileTransData fileTransData = {};
		fileTransData.filePath = itemSubPath;
		fileTransData.fileLen = fileSize;
		fileTransData.data.resize(BUFFER_SIZE);

		while (byteSentTotal < fileSize)
		{
			fileTransData.data.resize(BUFFER_SIZE);

			DWORD bytesToRead = (fileSize - byteSentTotal > BUFFER_SIZE) ? BUFFER_SIZE : fileSize - byteSentTotal;
			DWORD bytesActuallyRead;
			BOOL ok = FALSE;

			while (true)
			{
				ok = ReadFile(hFile, fileTransData.data.data(), bytesToRead, &bytesActuallyRead, NULL);

				dwErrCode = GetLastError();

				if (!ok)
				{
					CloseHandle(hFile);

					if (callback->FailedNotice(itemPath.c_str(), fileTransData.startIndex, BUFFER_SIZE, fileTransData.fileLen, true, false, dwErrCode) == CallFeedback::Retry)
						continue;
					else
						return false;
				}

				break;
			}

			if (bytesActuallyRead == 0)
				break;

			fileTransData.startIndex = byteSentTotal;
			byteSentTotal += bytesActuallyRead;

			fileTransData.data.resize(bytesActuallyRead);

			if (fileTransData.startIndex + bytesActuallyRead == fileSize)
				fileTransData.flags |= FileTransData::FileTransFlags::FTF_ItemTransEnd;

			Message message = {};
			MessageWriteHelper writter;
			MessageReadHelper reader;

			message.setContentAndTypeId(fileTransData);

			while (true)
			{
				if (!WriteAMessage(writter, message, socket))
				{
					CloseHandle(hFile);

					if (callback->FailedNotice(itemPath.c_str(), fileTransData.startIndex, BUFFER_SIZE, fileTransData.fileLen, true, false, dwErrCode) == CallFeedback::Retry)
						continue;
					else
						return false;
				}

				if (!ReadAMessage(reader, message, socket))
				{
					CloseHandle(hFile);

					if (callback->FailedNotice(itemPath.c_str(), fileTransData.startIndex, BUFFER_SIZE, fileTransData.fileLen, true, false, dwErrCode) == CallFeedback::Retry)
						continue;
					else
						return false;
				}
				else
				{
					callback->DoneNotice(itemPath.c_str(), fileTransData.startIndex, BUFFER_SIZE, fileTransData.fileLen, true, false);
					break;
				}
			}

			bool _break = false;

			while (true)
			{
				switch (message.getTypeId())
				{
				case Message::MessageTypeIds::MT_OperationAnswerType:
				{
					OperationAnswer* answer = (OperationAnswer*)message.getContentPtr();
					if (answer->operationAnswer == OperationAnswer::OperationAnswers::OA_Cancel ||
						answer->operationAnswer == OperationAnswer::OperationAnswers::OA_Failed)
					{
						CloseHandle(hFile);
						return false;
					}
					else
					{
						_break = true;
					}
					break;
				}
				default:
				{
					if (!ReadAMessage(reader, message, socket))
					{
						CloseHandle(hFile);
						return false;
					}
					else
					{
						continue;
					}
					break;
				}
				}

				if (_break)
					break;
			}
		}

		// Implementation for sending file
		CloseHandle(hFile);
		return true;
	}
	else
	{
		if (callback->DoNextNotice(itemPath.c_str(), true, true) != CallFeedback::Continue)
			return false;

		FileTransData fileTransData = {};
		fileTransData.flags |= FileTransData::FileTransFlags::FTF_ItemTransEnd | FileTransData::FileTransFlags::FTF_Directory;
		fileTransData.filePath = itemSubPath;
		fileTransData.startIndex = 0;
		fileTransData.data.resize(0);

		MessageReadHelper reader;
		MessageWriteHelper writer;
		Message message = {};

		message.setContentAndTypeId(fileTransData);

		while (true)
		{
			if (!WriteAMessage(writer, message, socket))
			{
				if (callback->FailedNotice(itemPath.c_str(), 0, 0, 0, true, true, WSAGetLastError()) == CallFeedback::Retry)
					continue;
				else
					return false;
			}

			if (!ReadAMessage(reader, message, socket))
			{
				if (callback->FailedNotice(itemPath.c_str(), 0, 0, 0, true, true, WSAGetLastError()) == CallFeedback::Retry)
					continue;
				else
					return false;
			}
			else
			{
				callback->DoneNotice(itemPath.c_str(), 0, 0, 0, true, true);
				break;
			}
		}
		
		bool _break = false;

		while (true)
		{
			switch (message.getTypeId())
			{
			case Message::MessageTypeIds::MT_OperationAnswerType:
			{
				OperationAnswer* answer = (OperationAnswer*)message.getContentPtr();
				if (answer->operationAnswer == OperationAnswer::OperationAnswers::OA_Cancel ||
					answer->operationAnswer == OperationAnswer::OperationAnswers::OA_Failed)
					return false;
				else
					_break = true;
				break;
			}
			default:
			{
				callback->OtherMessageReceive(message);

				if (!ReadAMessage(reader, message, socket))
					return false;
				else
					continue;
				break;
			}
			}

			if (_break)
				break;
		}

		return true;
	}
}

void SendTransEnd(SOCKET socket, DWORD dwErrCode)
{
	MessageWriteHelper writer;
	Message message = {};
	FileTransData fileTransData = {};
	fileTransData.flags |= FileTransData::FileTransFlags::FTF_TransEnd;
	fileTransData.fileLen = dwErrCode;
	message.setContentAndTypeId(fileTransData);
	WriteAMessage(writer, message, socket);
}

bool SendFileTreeSub(const std::wstring& root, const std::wstring& subPath, DWORD& dwErrCode, SOCKET socket, IFileNetTransOperationCallback* callback)
{
	std::wstring itemPath = subPath.empty() ? root : (root + L"\\" + subPath);
	std::wstring searchPath = itemPath + L"\\*";

	bool ok = SendItem(root, subPath, dwErrCode, socket, callback);

	if (!ok)
		return false;

	WIN32_FIND_DATAW data = {};

	HANDLE listHnadler = FindFirstFileExW(searchPath.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, NULL, FIND_FIRST_EX_CASE_SENSITIVE);

	dwErrCode = GetLastError();

	if (listHnadler == INVALID_HANDLE_VALUE)
		return false;

	do
	{
		if (!wcscmp(data.cFileName, L"..") || !wcscmp(data.cFileName, L"."))
			continue;

		std::wstring childSubPath = subPath.empty() ? data.cFileName : (subPath + L"\\" + data.cFileName);

		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			ok = SendFileTreeSub(root, childSubPath, dwErrCode, socket, callback);
		else
			ok = SendItem(root, childSubPath, dwErrCode, socket, callback);

		if (!ok)
			break;

	} while (FindNextFileW(listHnadler, &data));

	FindClose(listHnadler);

	return ok;
}

bool SendFileTree(std::wstring root, DWORD& dwErrCode, SOCKET socket, IFileNetTransOperationCallback* callback)
{
	if (root.back() == L'\\')
		root.pop_back();

	std::wstring rootBase = GetBasePath(root);
	std::wstring rootName = root.substr(rootBase.size(), root.size() - rootBase.size());

	if (rootName.size() != 0 && rootName.front() == L'\\')
		rootName.erase(rootName.begin());

	if (!(GetFileAttributesW(root.c_str()) & FILE_ATTRIBUTE_DIRECTORY))
	{
		bool ok = SendItem(rootBase, rootName, dwErrCode, socket, callback);

		SendTransEnd(socket, dwErrCode);

		return ok;
	}
	else
	{
		bool ok = SendFileTreeSub(rootBase, rootName, dwErrCode, socket, callback);

		SendTransEnd(socket, dwErrCode);

		return ok;
	}
}

bool ReceiveFileTree(std::wstring root, DWORD& dwErrCode, SOCKET socket, IFileNetTransOperationCallback* callback)
{
	constexpr ULONGLONG timeout = 15000;

	Message message;
	FileTransData fileTransData;
	MessageReadHelper reader;

	LARGE_INTEGER frequency = {};
	LARGE_INTEGER last_recv = {};
	LARGE_INTEGER current = {};

	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&last_recv);

	while (true)
	{
		if (ReadAMessage(reader, message, socket))
		{
			QueryPerformanceCounter(&last_recv);
			switch (message.getTypeId())
			{
			case Message::MessageTypeIds::MT_FileTransDataType:
			{
				if (!fileTransData.parseFromRawData(message.getContentPtr(), message.getContentByteLen()))
					return false;

				if (fileTransData.flags & FileTransData::FileTransFlags::FTF_TransEnd)
				{
					if (fileTransData.fileLen != ERROR_SUCCESS)
					{
						dwErrCode = fileTransData.fileLen;
						return false;
					}
					else
					{
						return true;
					}
				}

				std::wstring itemPath = root + L"\\" + fileTransData.filePath;

				if (fileTransData.flags & FileTransData::FileTransFlags::FTF_Directory)
				{
					BOOL ok = FALSE;

					while (true)
					{
						if (callback->DoNextNotice(itemPath.c_str(), false, true) != CallFeedback::Continue)
							return false;

						ok = CreateDirectoryW(itemPath.c_str(), NULL);

						dwErrCode = GetLastError();

						if (ok)
						{
							callback->DoneNotice(itemPath.c_str(), 0, 0, 0, false, true);
							break;
						}
						else
						{
							if (callback->FailedNotice(itemPath.c_str(), 0, 0, 0, false, true, dwErrCode) == CallFeedback::Retry)
								continue;
							else
								break;
						}
					}

					if (!ok && dwErrCode != ERROR_ALREADY_EXISTS)
					{
						OperationAnswer answer = {};
						answer.operationAnswer = OperationAnswer::OperationAnswers::OA_Failed;
						answer.win32ErrCode = dwErrCode;

						MessageWriteHelper writter;
						Message message;

						message.setContentAndTypeId(answer);
						WriteAMessage(writter, message, socket);

						return false;
					}
					else
					{
						OperationAnswer answer = {};
						answer.operationAnswer = OperationAnswer::OperationAnswers::OA_Success;
						answer.win32ErrCode = dwErrCode;

						MessageWriteHelper writter;
						Message message;

						message.setContentAndTypeId(answer);
						WriteAMessage(writter, message, socket);
					}
				}
				else
				{
					if (callback->DoNextNotice(itemPath.c_str(), false, false) != CallFeedback::Continue)
						return false;

					HANDLE hFile = INVALID_HANDLE_VALUE;
					BOOL ok = FALSE;
					DWORD bytesWritten;

					while (true)
					{
						hFile = CreateFileW(itemPath.c_str(), GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

						dwErrCode = GetLastError();

						if (hFile == INVALID_HANDLE_VALUE)
						{
							if (callback->FailedNotice(itemPath.c_str(), fileTransData.startIndex, fileTransData.data.size(), fileTransData.fileLen, false, true, dwErrCode) == CallFeedback::Retry)
								continue;
							else
								return false;
						}

						ok = SetFilePointerEx(hFile, *(LARGE_INTEGER*)&fileTransData.startIndex, NULL, FILE_BEGIN);

						dwErrCode = GetLastError();

						if (!ok)
						{
							CloseHandle(hFile);

							if (callback->FailedNotice(itemPath.c_str(), fileTransData.startIndex, fileTransData.data.size(), fileTransData.fileLen, false, false, dwErrCode) == CallFeedback::Retry)
								continue;
							else
								return false;
						}

						ok = WriteFile(hFile, fileTransData.data.data(), fileTransData.data.size(), &bytesWritten, NULL);

						dwErrCode = GetLastError();

						CloseHandle(hFile);

						if (ok)
						{
							callback->DoneNotice(itemPath.c_str(), fileTransData.startIndex, fileTransData.data.size(), fileTransData.fileLen, false, false);
							break;
						}
						else
						{
							if (callback->FailedNotice(itemPath.c_str(), fileTransData.startIndex, fileTransData.data.size(), fileTransData.fileLen, false, false, dwErrCode) == CallFeedback::Retry)
								continue;
							else
								break;
						}
					}

					if (!ok || bytesWritten != fileTransData.data.size())
					{
						OperationAnswer answer = {};
						answer.operationAnswer = OperationAnswer::OperationAnswers::OA_Failed;
						answer.win32ErrCode = dwErrCode;

						MessageWriteHelper writter;
						Message message;

						message.setContentAndTypeId(answer);
						WriteAMessage(writter, message, socket);

						return false;
					}
					else
					{
						OperationAnswer answer = {};
						answer.operationAnswer = OperationAnswer::OperationAnswers::OA_Success;
						answer.win32ErrCode = dwErrCode;

						MessageWriteHelper writter;
						Message message;

						message.setContentAndTypeId(answer);
						WriteAMessage(writter, message, socket);
					}
				}
				continue;
			}
			default:
				callback->OtherMessageReceive(message);
				continue;
			}
		}
		QueryPerformanceCounter(&current);

		if (((current.QuadPart - last_recv.QuadPart) * 1000) / frequency.QuadPart < timeout)
			break;
	}

	return false;
}
