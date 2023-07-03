#ifndef __SOCKETS_H
#define __SOCKETS_H

#include <WinSock2.h>

class SockLibInit
{
	bool inited = false;
	static SockLibInit obj;
private:
	SockLibInit();
	~SockLibInit();
public:
	static bool isInited() { return obj.inited; }
};

class ListenSocket
{
private:
	SOCKET listener;
public:
	ListenSocket() : listener(INVALID_SOCKET) {}
	int startListen(unsigned short port);
	SOCKET acceptSocket(sockaddr* addr, int* addrlen);
	void endListen();
	~ListenSocket();
};

#endif