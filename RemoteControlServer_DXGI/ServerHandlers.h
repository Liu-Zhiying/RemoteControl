#ifndef _SERVER_HANDLERS_H
#define _SERVER_HANDLERS_H

#include <Winsock2.h>
#include "Protocols.h"

//监听socket
class ListenSocket
{
private:
	SOCKET listener;
	//接受请求
	SOCKET acceptSocket(sockaddr* addr, int* addrlen);
public:
	ListenSocket() : listener(INVALID_SOCKET) {}
	//创建socket并监听
	void startListen(unsigned short port);
	//结束监听释放socket
	void endListen();
	//仅调用endListen
	~ListenSocket();
};

class ClientSocket
{

public:
	ClientSocket(SOCKET _clientSock) : clientSock(_clientSock) {}
	void RunHandler();
	bool DealFileOperationRequest(Message& msg, SOCKET clientSock, HANDLE hLockMutex);
	bool DealRemoteControlRequest(Message& msg, SOCKET clientSock, HANDLE hLockMutex);

private:
	SOCKET clientSock;

	struct DealEntryInfo
	{
		bool (ClientSocket::* pDealFunc)(Message& request, SOCKET clientSock, HANDLE hMutex);
		typeid_t msgTypeId;
	};

	static DealEntryInfo dealEntries[2];

	bool DealDeleteFileOperationRequest(FileOperationRequest& request, SOCKET clientSock);
	bool DealListFileOperationRequest(FileOperationRequest& request, SOCKET clientSock);
	bool DealMoveFileOperationRequest(FileOperationRequest& request, SOCKET clientSock);
	bool DealCopyFileOperationRequest(FileOperationRequest& request, SOCKET clientSock);
	bool DealRenameFileOperationRequest(FileOperationRequest& request, SOCKET clientSock);
	bool DealDownloadFileOperationRequest(FileOperationRequest& request, SOCKET clientSock);
	bool DealUploadFileOperationRequest(FileOperationRequest& request, SOCKET clientSock);
	bool DealCreateFileOperationRequest(FileOperationRequest& request, SOCKET clientSock);

};

#endif
