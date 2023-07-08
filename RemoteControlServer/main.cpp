#include "Sockets.h"
#include <Windows.h>
#include <stdio.h>
#include "Protocols.h"
#include "FileOperations.h"

int main()
{
	if (!SockLibInit::isInited())
	{
		MessageBoxW(NULL, L"Ws2_32 library can not be initialized", L"Error", MB_OK);
	}

	ListenSocket sock;
	if (!sock.startListen(9000))
	{
		Message msg;
		FileListResult result;
		ListDirectory(L"D:\\*", result.infos);
		msg.setContentAndTypeId(Message::MessageTypeIds::FileListResultType, &result);
		MessageAsyncWriterHelper helper;
		helper.initMessage(&msg);

		SOCKET clientSock = sock.acceptSocket(NULL, 0);
		

		for(FileInfo& f : result.infos)
		{
			wprintf(L"%s\n", f.cFileName);
		}

		ReadWriteTask task;
		int sendByteLen = 0;
		do
		{
			task = helper.getNextWriteTask();
			sendByteLen = (int)send(clientSock, (char*)task.dataStart, task.dataByteLen, 0);
		} while (sendByteLen >= 0 && !helper.writeTaskFeedback(sendByteLen, false));
		if (sendByteLen < 0)
			helper.writeTaskFeedback(0, true);

		closesocket(clientSock);
	}
	else
	{
		printf("Listen failed\n");
	}
}