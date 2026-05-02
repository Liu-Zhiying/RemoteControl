#include "FileOperations.h"
#include "dbgprint.h"
#include <string.h>


DefaultOperationCallback::CallFeedback DefaultOperationCallback::DoNextNotice(LPCWSTR pFileName, bool isDirectory)
{
	dbgwprintf(L"start Delete item %s!\n", pFileName);
	return CallFeedback::Continue;
}
void DefaultOperationCallback::DoneNotice(LPCWSTR pFileName, bool isDirectory)
{
	dbgwprintf(L"Delete item %s finished!\n", pFileName);
}
DefaultOperationCallback::CallFeedback DefaultOperationCallback::FailedNotice(LPCWSTR pFileName, bool isDirectory, DWORD dwErrCode)
{
	dbgwprintf(L"Delete item %s failed, err code = %u!\n", pFileName, dwErrCode);
	return CallFeedback::Cancel;
}

DefaultOperationCallback defaultCallbackObj;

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

bool DeleteFileTreeWithCallbackImpl(std::wstring& root, LPCWSTR sub, DWORD& dwErrCode, IOperationCallback& callback)
{
	WIN32_FIND_DATAW data = {};
	IOperationCallback::CallFeedback feedback = {};
	BOOL deleteResult = FALSE;
	std::wstring full = root + sub;
	std::wstring search = full + L'*';
		search ;

	HANDLE listHnadler = FindFirstFileExW(search.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, NULL, FIND_FIRST_EX_CASE_SENSITIVE);

	dwErrCode = GetLastError();

	if (listHnadler == INVALID_HANDLE_VALUE)
		return false;

	do
	{
		if (!wcscmp(data.cFileName, L"..") || !wcscmp(data.cFileName, L"."))
			continue;

		std::wstring newSub = sub;
		newSub += L"\\";
		newSub += data.cFileName;
		std::wstring newFull = root + L"\\" + newSub;

		if (feedback != IOperationCallback::CallFeedback::Cancel)
		{
			if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			{
				if (!DeleteFileTreeWithCallbackImpl(root, newSub.c_str(), dwErrCode, callback))
					break;
			}
			else
			{
				while (true)
				{
					feedback = callback.DoNextNotice(newFull.c_str(), false);
					if (feedback != IOperationCallback::Continue)
					{
						deleteResult = FALSE;
						dwErrCode = ERROR_CANCELLED;
						break;
					}
					deleteResult = DeleteFileW(newFull.c_str());
					dwErrCode = GetLastError();
					if (deleteResult || dwErrCode == ERROR_FILE_NOT_FOUND)
					{
						callback.DoneNotice(newFull.c_str(), false);
						break;
					}
					else
					{
						feedback = callback.FailedNotice(newFull.c_str(), false, dwErrCode);
						if (feedback != IOperationCallback::CallFeedback::Retry)
							break;
					}
				}
				if (!deleteResult && dwErrCode != ERROR_FILE_NOT_FOUND)
					break;
			}
		}
		else
		{
			dwErrCode = ERROR_CANCELLED;
			break;
		}

	} while (FindNextFileW(listHnadler, &data));

	FindClose(listHnadler);

	dwErrCode = GetLastError();
	if (dwErrCode != ERROR_NO_MORE_FILES)
		return false;

	while (true)
	{
		feedback = callback.DoNextNotice(full.c_str(), true);
		if (feedback != IOperationCallback::CallFeedback::Continue)
		{
			deleteResult = FALSE;
			dwErrCode = ERROR_CANCELLED;
			break;
		}
		deleteResult = RemoveDirectoryW(full.c_str());
		dwErrCode = GetLastError();
		if (deleteResult || dwErrCode == ERROR_FILE_NOT_FOUND)
		{
			callback.DoneNotice(full.c_str(), false);
			break;
		}
		else if (callback.FailedNotice(full.c_str(), false, dwErrCode)
			!= IOperationCallback::CallFeedback::Retry)
		{
			break;
		}
	}

	return deleteResult;
}

bool DeleteFileTreeWithCallback(std::wstring root, DWORD& dwErrCode, IOperationCallback& callback)
{
	if (!(GetFileAttributesW(root.c_str()) & FILE_ATTRIBUTE_DIRECTORY))
	{
		bool ok = DeleteFileW(root.c_str());
		dbgwprintf(L"Delete file %s %s!", root.c_str(), ok ? L"Successd" : L"Failed");
		return ok;
	}

	if (root[root.size() - 1] != L'\\')
		root.push_back('\\');
	return DeleteFileTreeWithCallbackImpl(root, L"", dwErrCode, callback);
}

bool DeleteFileTreeWithCallback(std::wstring root, DWORD& dwErrCode)
{
	return DeleteFileTreeWithCallback(root, dwErrCode, defaultCallbackObj);
}

bool DeleteFileTreeWithCallback(std::wstring root)
{
	DWORD dwErrCode;
	return DeleteFileTreeWithCallback(root, dwErrCode, defaultCallbackObj);
}
