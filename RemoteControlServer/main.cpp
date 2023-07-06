
#include "Sockets.h"
#include <Windows.h>
#include "Crc.h"
#include "FileOperations.h"
#include <stdint.h>
#include <stdio.h>
#include <iostream>
#include <string>

int main()
{
	wprintf(L"%s\n", GetMountedPartitionLetters().c_str());

	if (!SockLibInit::isInited())
	{
		MessageBoxW(NULL, L"Ws2_32 library can not be initialized", L"Error", MB_OK);
	}
}