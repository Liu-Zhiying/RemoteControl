#include "Sockets.h"

SockLibInit SockLibInit::obj;

SockLibInit::SockLibInit()
{
	if (!inited)
	{
		WSADATA data = {};
		inited = !WSAStartup(MAKEWORD(2, 2), &data);
	}
}

SockLibInit::~SockLibInit()
{
	if (inited)
		inited = WSACleanup();
}

int ListenSocket::startListen(unsigned short port)
{
	listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (listener == INVALID_SOCKET)
		return -1;

	sockaddr_in addr{};

	addr.sin_family = AF_INET;
	addr.sin_port = htons(port);
	addr.sin_addr.S_un.S_addr = INADDR_ANY;

	if (bind(listener, (sockaddr*)&addr, sizeof addr))
	{
		closesocket(listener);
		listener = INVALID_SOCKET;
		return -2;
	}

	if (listen(listener, 10))
	{
		closesocket(listener);
		listener = INVALID_SOCKET;
		return -3;
	}

	return 0;
}

SOCKET ListenSocket::acceptSocket(sockaddr* addr, int* addrlen)
{
	if (listener != INVALID_SOCKET)
		return accept(listener, addr, addrlen);
	else
		return INVALID_SOCKET;
}

void ListenSocket::endListen()
{
	if (listener != INVALID_SOCKET)
		closesocket(listener);
}

ListenSocket::~ListenSocket()
{
	endListen();
}
