#ifndef __SOCKETS_H
#define __SOCKETS_H

#include <WinSock2.h>

//初始化winsocket
class SockLibInit
{
	bool inited = false;
	static SockLibInit obj;
private:
	//初始化和释放winsock资源.
	SockLibInit();
	~SockLibInit();
public:
	//是否初始化
	static bool isInited() { return obj.inited; }
};

//监听socket
class ListenSocket
{
private:
	SOCKET listener;
public:
	ListenSocket() : listener(INVALID_SOCKET) {}
	//创建socket并监听
	int startListen(unsigned short port);
	//接受请求
	SOCKET acceptSocket(sockaddr* addr, int* addrlen);
	//结束监听释放socket
	void endListen();
	//仅调用endListen
	~ListenSocket();
};

#endif