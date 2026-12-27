#ifndef _FILE_NET_TRANS_OPERATION_PROGRESS_CALLBACK_H

#include "Server Files/FileOperations.h"
#include "Server Files/Utils.h"
#include "NetworkThreadEntry.h"
#include <afxwin.h>

#define WM_CONTINUE_PROGRESS (WM_USER + 30)
#define WM_SHOW_PROGRESS (WM_USER + 31)
#define WM_RETRY_PROGRESS (WM_USER + 31)

class FileNetTransOperationProgressCallback : public DefaultFileNetTransOperationCallback
{
	HWND hWnd;
	// 目标等待 10 微秒		
	void DelayAwhile()
	{
		LARGE_INTEGER start, current, freq;
		QueryPerformanceFrequency(&freq);
		QueryPerformanceCounter(&start);
		LONGLONG targetTicks = freq.QuadPart * 10 / 1000000;
		do {
			QueryPerformanceCounter(&current);
		} while (current.QuadPart - start.QuadPart < targetTicks);
	}

public:

	FileNetTransOperationProgressCallback(HWND _hWnd) : hWnd(_hWnd) {}

	virtual CallFeedback DoNextNotice(LPCWSTR filename, bool isSend, bool isDirectory)
	{
		DefaultFileNetTransOperationCallback::DoNextNotice(filename, isSend, isDirectory);

		if (SendMessage(hWnd, WM_CONTINUE_PROGRESS, 0, 0))
			return CallFeedback::Continue;
		else
			return CallFeedback::Cancel;
	}
	virtual void DoneNotice(LPCWSTR filename, UINT64 startIndex, UINT64 size, UINT64 fileSize, bool isSend, bool isDirectory)
	{
		DefaultFileNetTransOperationCallback::DoneNotice(filename, startIndex, size, fileSize, isSend, isDirectory);

		CString statusText;

#if defined(UNICODE) || defined(_UNICODE)
		if (isDirectory)
			statusText.Format(_T("Directory %s %s"), filename, isSend ? _T("sent") : _T("received"));
		else
			statusText.Format(_T("File %s. size = %llu %llu/%llu bytes %s"), filename, size, startIndex, fileSize, isSend ? _T("sent") : _T("received"));
#else
		if (isDirectory)
			statusText.Format(_T("Directory %s %s"), WideToMultiByte(filename).c_str(), isSend ? _T("sent") : _T("received"));
		else
			statusText.Format(_T("File %s. size = %llu %llu/%llu bytes %s"), WideToMultiByte(filename).c_str(), size, startIndex, fileSize, isSend ? _T("sent") : _T("received"));
#endif
		
		

		SendMessage(hWnd, WM_SHOW_PROGRESS, (WPARAM)&statusText, 0);

		DelayAwhile();
	}
	virtual CallFeedback FailedNotice(LPCWSTR filename, UINT64 startIndex, UINT64 size, UINT64 fileSize, bool isSend, bool isDirectory, DWORD dwErrCode)
	{
		DefaultFileNetTransOperationCallback::FailedNotice(filename, startIndex, size, fileSize, isSend, isDirectory, dwErrCode);
	
		CString statusText;

#if defined(UNICODE) || defined(_UNICODE)
		if (isDirectory)
			statusText.Format(_T("Directory %s %s failed"), filename, isSend ? _T("sent") : _T("received"));
		else
			statusText.Format(_T("File %s. size = %llu %llu/%llu bytes %s failed"), filename, size, startIndex, fileSize, isSend ? _T("sent") : _T("received"));
#else
		if (isDirectory)
			statusText.Format(_T("Directory %s %s failed"), WideToMultiByte(filename).c_str(), isSend ? _T("sent") : _T("received"));
		else
			statusText.Format(_T("File %s. size = %llu %llu/%llu bytes %s failed"), WideToMultiByte(filename).c_str(), size, startIndex, fileSize, isSend ? _T("sent") : _T("received"));
#endif

		if (SendMessage(hWnd, WM_RETRY_PROGRESS, (WPARAM)&statusText, 0))
			return CallFeedback::Continue;
		else
			return CallFeedback::Cancel;
	}

	virtual void OtherMessageReceive(Message& message)
	{
		Message* pMessage = CREATE_EMPTY_MESSAGE();

		*pMessage = message;

		PostMessage(hWnd, WM_RECVMSG, (WPARAM)pMessage, NULL);
	}
};

#endif // !_FILE_NET_TRANS_OPERATION_PROGRESS_CALLBACK_H

