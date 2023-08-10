#ifndef __FILE_OPERATIONS_H
#define __FILE_OPERATIONS_H

#include <Windows.h>
#include <string>
#include <stdint.h>
#include <list>
#include "DateTime.h"

using filelen_t = uint64_t;

struct FileInfo
{
	DWORD    dwFileAttributes;
	DateTime creationTime;
	DateTime lastAccessTime;
	DateTime lastWriteTime;
	DWORD    nFileSizeHigh;
	DWORD    nFileSizeLow;
	WCHAR    cFileName[MAX_PATH];
};

//执行前，执行后，或者失败的回调接口
class IOperationCallback
{
public:
	enum CallFeedback
	{
		Continue = 0,
		Cancel = 1,
		Retry = 2
	};
	enum CallReason
	{
		ToDoNext = 1,
		Done = 2,
		Failed = 3
	};
	//下一个通知
	//除非返回 Cancel 否则继续删除
	virtual CallFeedback DoNextNotice(LPCWSTR pFileName, bool isDirectory) = 0;
	//完成通知
	virtual void DoneNotice(LPCWSTR pFileName, bool isDirectory) = 0;
	//失败通知
	//除非返回 Retry 重试 否则终止
	virtual CallFeedback FailedNotice(LPCWSTR pFileName, bool isDirectory, DWORD dwErrCode) = 0;
	virtual ~IOperationCallback() {};
};

//默认的callback类型，调试时打印日志，不调试啥也不做
//可以继承这个类型，并调用其方法，从而打印日志
class DefaultOperationCallback : public IOperationCallback
{
public:
	virtual CallFeedback DoNextNotice(LPCWSTR pFileName, bool isDirectory);
	virtual void DoneNotice(LPCWSTR pFileName, bool isDirectory);
	virtual CallFeedback FailedNotice(LPCWSTR pFileName, bool isDirectory, DWORD dwErrCode);
	virtual ~DefaultOperationCallback() {};
};

//获取盘符
std::wstring GetMountedPartitionLetters();
//列出目录下的直接目录和文件（要使用通配符号）
bool ListSubItems(LPCWSTR lpszwPath, std::list<FileInfo>& infos, DWORD& dwErrCode);
//递归删除目录
bool DeleteFileTreeWithCallback(std::wstring root, DWORD& dwErrCode, IOperationCallback& callback);
bool DeleteFileTreeWithCallback(std::wstring root, DWORD& dwErrCode);
bool DeleteFileTreeWithCallback(std::wstring root);

#endif // __FILE_OPERATION_H

