
#include "ApplicationInit.h"
#include "ServerHandlers.h"
#include "Config.h"
#include <stdio.h>

int main(int argc, char** argv)
{
	if (!Application::getInstance().isInited())
		return 0;

	LoadConfig();

	globalConfig.encryptoKey;
	
	if (argc > 1)
	{
		//（对于子进程）使用父进程给的句柄进行通讯
		SOCKET s = NULL;
		sscanf_s(argv[1], "%p", (void**)&s);
		ClientSocket sock(s);
		sock.RunHandler();
		closesocket(s);
	}
	else
	{
		ListenSocket sock;
		sock.startListen(globalConfig.listenPort);
	}
		
	return 0;
}