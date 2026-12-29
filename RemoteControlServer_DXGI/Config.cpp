#include "Config.h"
#include <Windows.h>

Config globalConfig;

void LoadConfig()
{
    wchar_t iniPath[MAX_PATH] = { 0 };
    // lpPath 传 NULL 时，函数会自动使用当前进程的 PATH 环境变量作为搜索路径
    DWORD len = SearchPathW(
        NULL,                  // 使用当前进程的 PATH
        L"config.ini",   // 要查找的文件名
        NULL,                  // 自动补充系统默认的可执行文件扩展名
        MAX_PATH,              // 缓冲区大小
        iniPath,                // 存储找到的完整路径
        NULL                   // 不需要文件名的起始地址指针
    );

	globalConfig = {};

    wchar_t host[256] = { 0 };
    // 缓冲区大小传数组元素个数，而非字节数[reference:1]
    GetPrivateProfileStringW(L"Server", L"encryptoKey", L"", host, _countof(host), iniPath);

    globalConfig.encryptoKey = host;

    globalConfig.listenPort = GetPrivateProfileIntW(L"Server", L"listenPort", 9000, iniPath);

    return;
}
