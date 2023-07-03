#include <Windows.h>
#include "Sockets.h"

int main()
{
	if (!SockLibInit::isInited())
	{
		MessageBoxW(NULL, L"Ws2_32 library can not be initialized", L"Error", MB_OK);
	}
}