#ifndef __CONFIG_H
#define __CONFIG_H

#include <string>

struct Config
{
	//加密密码，非空需要密码才能连接
	std::wstring encryptoKey;
	//监听端口
	unsigned short listenPort;
};

extern Config globalConfig;

void LoadConfig();

#endif
