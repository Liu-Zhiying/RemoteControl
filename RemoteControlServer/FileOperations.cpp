#include "FileOperations.h"
#include <cstring>

std::wstring GetMountedPartitionLetters()
{
    std::wstring result;
    DWORD driveNameLen =  GetLogicalDriveStringsW(0, NULL) + 1;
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

bool ListDirectory(LPCWSTR lpszwPatrh, std::vector<FileInfo>& infos)
{
    WIN32_FIND_DATAW data = {};
    FileInfo fileInfo = {};
    SYSTEMTIME time = {};
    HANDLE listHnadler = FindFirstFileExW(lpszwPatrh, FindExInfoBasic, &data, FindExSearchNameMatch, NULL, FIND_FIRST_EX_CASE_SENSITIVE);
    if (listHnadler == INVALID_HANDLE_VALUE)
        return false; 
    do
    {
        
        memcpy(fileInfo.cFileName, data.cFileName, sizeof fileInfo.cFileName);
        memcpy(fileInfo.cAlternateFileName, data.cAlternateFileName, sizeof fileInfo.cAlternateFileName);
        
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
    FindClose(listHnadler);
    if (GetLastError() == ERROR_NO_MORE_FILES)
        return true;
    else
        return false;
}
