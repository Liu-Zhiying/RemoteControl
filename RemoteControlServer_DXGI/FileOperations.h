#ifndef __FILE_OPERATIONS_H
#define __FILE_OPERATIONS_H

#include "Protocols.h"
#include <Windows.h>
#include <string>
#include <stdint.h>
#include <list>

enum CallFeedback
{
	Continue = 0,
	Cancel = 1,
	Retry = 2
};

//执行前，执行后，或者失败的回调接口
class IDeleteOperationCallback
{
public:
	//下一个通知
	//除非返回 Cancel 否则继续删除
	virtual CallFeedback DoNextNotice(LPCWSTR pFileName, bool isDirectory) = 0;
	//完成通知
	virtual void DoneNotice(LPCWSTR pFileName, bool isDirectory) = 0;
	//失败通知
	//除非返回 Retry 重试 否则终止
	virtual CallFeedback FailedNotice(LPCWSTR pFileName, bool isDirectory, DWORD dwErrCode) = 0;
	virtual ~IDeleteOperationCallback() {};
};

//默认的callback类型，调试时打印日志，不调试啥也不做
//可以继承这个类型，并调用其方法，从而打印日志
class DefaultDeleteOperationCallback : public IDeleteOperationCallback
{
public:
	virtual CallFeedback DoNextNotice(LPCWSTR pSourceFileName, bool isDirectory);
	virtual void DoneNotice(LPCWSTR pFileName, bool isDirectory);
	virtual CallFeedback FailedNotice(LPCWSTR pFileName, bool isDirectory, DWORD dwErrCode);
	virtual ~DefaultDeleteOperationCallback() {};
};

//执行前，执行后，或者失败的回调接口
class ICopyMoveOperationCallback
{
public:
	//下一个通知
	//除非返回 Cancel 否则继续删除
	virtual CallFeedback DoNextNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory) = 0;
	//完成通知
	virtual void DoneNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory) = 0;
	//失败通知
	//除非返回 Retry 重试 否则终止
	virtual CallFeedback FailedNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory, DWORD dwErrCode) = 0;
	virtual CallFeedback RemoveSourceFailedNotice(LPCWSTR pSourceFileName, bool isDirectory, DWORD dwErrCode) = 0;
	virtual bool ReWriteDestNotice(LPCWSTR pDestnationFileName, bool isDirectory, DWORD dwErrCode) = 0;
	virtual ~ICopyMoveOperationCallback() {}
};

class DefaultCopyMoveOperationCallback : public ICopyMoveOperationCallback
{
public:
	virtual CallFeedback DoNextNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory);
	virtual void DoneNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory);
	virtual CallFeedback FailedNotice(LPCWSTR pSourceFileName, LPCWSTR pDestnationFileName, bool isCopy, bool isDirectory, DWORD dwErrCode);
	virtual CallFeedback RemoveSourceFailedNotice(LPCWSTR pSourceFileName, bool isDirectory, DWORD dwErrCode);
	virtual bool ReWriteDestNotice(LPCWSTR pDestnationFileName, bool isDirectory, DWORD dwErrCode);
	virtual ~DefaultCopyMoveOperationCallback() {}
};

class IFileNetTransOperationCallback
{
public:
	virtual CallFeedback DoNextNotice(LPCWSTR filename, bool isSend, bool isDirectory) = 0;
	virtual void DoneNotice(LPCWSTR filename, UINT64 startIndex, UINT64 size, UINT64 fileSize, bool isSend, bool isDirectory) = 0;
	virtual CallFeedback FailedNotice(LPCWSTR filename, UINT64 startIndex, UINT64 size, UINT64 fileSize, bool isSend, bool isDirectory, DWORD dwErrCode) = 0;
	virtual void OtherMessageReceive(Message& message) = 0;
	virtual ~IFileNetTransOperationCallback() {}
};

class DefaultFileNetTransOperationCallback : public IFileNetTransOperationCallback
{
public:
	virtual CallFeedback DoNextNotice(LPCWSTR filename, bool isSend, bool isDirectory);
	virtual void DoneNotice(LPCWSTR filename, UINT64 startIndex, UINT64 size, UINT64 fileSize, bool isSend, bool isDirectory);
	virtual CallFeedback FailedNotice(LPCWSTR filename, UINT64 startIndex, UINT64 size, UINT64 fileSize, bool isSend, bool isDirectory, DWORD dwErrCode);
	virtual void OtherMessageReceive(Message& message);
	virtual ~DefaultFileNetTransOperationCallback() {}
};

extern DefaultFileNetTransOperationCallback defaultFileNetTransOperationCallbackObj;

//获取盘符
std::wstring GetMountedPartitionLetters();
//列出目录下的直接目录和文件（要使用通配符号）
bool ListSubItems(LPCWSTR lpszwPath, std::list<FileInfo>& infos, DWORD& dwErrCode);
//递归删除目录
bool DeleteFileTreeWithCallback(std::wstring root, DWORD& dwErrCode, IDeleteOperationCallback& callback);
bool DeleteFileTreeWithCallback(std::wstring root, DWORD& dwErrCode);
bool DeleteFileTreeWithCallback(std::wstring root);
//复制移动目录
bool CopyMoveFileTreeWithCallback(std::wstring sourceRoot, std::wstring DestRoot, bool isCopy, DWORD& dwErrCode, ICopyMoveOperationCallback& callback);
bool CopyMoveFileTreeWithCallback(std::wstring sourceRoot, std::wstring DestRoot, bool isCopy, DWORD& dwErrCode);
bool CopyMoveFileTreeWithCallback(std::wstring sourceRoot, std::wstring DestRoot, bool isCopy);

bool SendFileTree(std::wstring root, DWORD& dwErrCode, SOCKET socket, IFileNetTransOperationCallback* callback = &defaultFileNetTransOperationCallbackObj);
bool ReceiveFileTree(std::wstring root, DWORD& dwErrCode, SOCKET socket, IFileNetTransOperationCallback* callback = &defaultFileNetTransOperationCallbackObj);

#endif // __FILE_OPERATION_H

