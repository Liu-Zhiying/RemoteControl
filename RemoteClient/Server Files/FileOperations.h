#ifndef __FILE_OPERATIONS_H
#define __FILE_OPERATIONS_H

#include <Windows.h>
#include <string>
#include <vector>
#include "DateTime.h"

struct FileInfo
{
	DWORD    dwFileAttributes;
	DateTime creationTime;
	DateTime lastAccessTime;
	DateTime lastWriteTime;
	DWORD    nFileSizeHigh;
	DWORD    nFileSizeLow;
	WCHAR    cFileName[MAX_PATH];
	WCHAR    cAlternateFileName[14];
};


//函数在Client种不使用
//获取盘符
//std::wstring GetMountedPartitionLetters();
//bool ListDirectory(LPCWSTR lpszwPatrh, std::vector<FileInfo>& infos);

#endif // __FILE_OPERATION_H

