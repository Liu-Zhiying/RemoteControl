#ifndef __FILE_OPERATIONS_H
#define __FILE_OPERATIONS_H

#include <Windows.h>
#include <string>
#include <vector>
#include <stdint.h>
#include "DateTime.h"

using filelen_t = uint64_t;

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

//»ñÈ¡ÅÌ·û
std::wstring GetMountedPartitionLetters();
bool ListDirectory(LPCWSTR lpszwPatrh, std::vector<FileInfo>& infos);

#endif // __FILE_OPERATION_H

