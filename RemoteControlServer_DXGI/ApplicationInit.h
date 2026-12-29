#ifndef __APPLICATION_INIT_H
#define __APPLICATION_INIT_H

#include <WinSock2.h>
#include <Windows.h>
#include <string>

const DWORD RECV_TIMEOUT = 20000;

class Application
{
	Application();
	~Application();
	HANDLE hMutex;
	static Application app;
	std::wstring appPath;
	bool inited;
public:
	bool isInited() { return inited; }
	static Application& getInstance() { return app; }
	std::wstring& getAppPath();
	HANDLE getLockMutex() { return hMutex; }
};

#endif