#include "ApplicationInit.h"
#include "ScreenCapture.h"

Application::Application()
{

	inited = false;
	hMutex = NULL;

	WCHAR szAppPath[MAX_PATH] = {};

	if (!GetModuleFileNameW(GetModuleHandleW(NULL), szAppPath, MAX_PATH))
	{
		MessageBoxW(NULL, L"Can not get application path!", L"Error", MB_OK);
		return;
	}

	appPath = szAppPath;

	WSADATA data = {};
	//初始化socket库
	if (WSAStartup(MAKEWORD(2, 2), &data))
	{
		MessageBoxW(NULL, L"Ws2_32 library can not be initialized", L"Error", MB_OK);
		return;
	}

	/*
	//阻止32位程序运行在64系统上
	//因为数据定义不同
	BOOL isWow64Process;
	IsWow64Process(GetCurrentProcess(), &isWow64Process);

	if (isWow64Process)
	{
		MessageBoxW(NULL, L"32 bit program can not run on 64 bit Window,\r\n"
			L"becase data struct defination is diffierent!", L"Error:", MB_OK);
		return;
	}
	*/

	//检查是否能远控（是否可以截取屏幕）
	if (!ScreenCapture::getInstance().init())
	{
		MessageBoxW(NULL, L"DirectX initilization failed, can not use remote control function", L"Warning", MB_OK);
	}
	else
	{
		//初始化 Mutex 用于保证一台机器上只有一个远程控制连接
		hMutex = CreateMutexW(NULL, FALSE, L"RemoteControlLock");
		if (hMutex == NULL)
		{
			MessageBoxW(NULL, L"Can not get mutex for lock remote control.\r\n"
				, L"Error:", MB_OK);
			return;
		}
	}

	inited = true;
}

Application::~Application()
{
	if (hMutex != NULL)
		CloseHandle(hMutex);
	WSACleanup();
}

std::wstring& Application::getAppPath()
{
	// TODO: 在此处插入 return 语句
	return appPath;
}

Application Application::app;
