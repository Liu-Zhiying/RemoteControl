#include "FileOperations.h"
#include "dbgprint.h"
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

DefaultDeleteOperationCallback defaultDeleteCallbackObj;

DefaultCopyMoveOperationCallback defaultMoveCopyCallbackObj;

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

	if (root.size() > 0 && root[root.size() - 1] != L'\\')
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
			DWORD attr = GetFileAttributesW(destFullName.c_str());
			if (attr == INVALID_FILE_ATTRIBUTES || (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)))
			{
				while (true)
				{
					feedback = callback.DoNextNotice(sourceFullName.c_str(), destFullName.c_str(), isCopy, true);
					if (feedback != CallFeedback::Continue)
					{
						operationResult = FALSE;
						break;
					}

					operationResult = CreateDirectoryW(destFullName.c_str(), NULL);
					dwErrCode = GetLastError();

					if (!operationResult)
					{
						feedback = callback.FailedNotice(sourceFullName.c_str(), destFullName.c_str(), isCopy, true, dwErrCode);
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
						callback.DoneNotice(sourceFullName.c_str(), destFullName.c_str(), isCopy, true);
						break;
					}
				}

				if (!operationResult)
					break;

			}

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
			{
				return true;
			}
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
		std::wstring sourceName = sourceRoot.substr(sourceRootBase.size(), sourceRoot.size() - sourceRootBase.size());

		if (sourceName.size() != 0)
			DestRoot += sourceName;

		CallFeedback feedback = {};
		BOOL operationResult = TRUE;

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
					break;
				}
			}

			if (!operationResult)
				return false;
		}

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
