#ifndef __PROTOCOLS_H
#define __PROTOCOLS_H

#include "Crc.h"
#include "FileOperations.h"
#include <stdint.h>
#include <vector>
#include <string>

using bytelen_t = size_t;
using typeid_t = uint32_t;
using flags_t = uint32_t;

class ContentConvertable
{
public:
	// 获取转换数据包的长度
	virtual bytelen_t getRawDataByteLen() = 0;
	// 从数据包转换到类型
	virtual bool parseFromRawData(void* rawData, size_t byteLen) = 0;
	// 转换到数据包
	virtual void parseToRawData(void* rawData, size_t byteLen) = 0;
};

class Message
{
public:
	enum MessageTypeIds
	{
		//空类型
		ReservedType = 0,
		//FileOperationRequest 
		FileOperationRequestType = 1,
		//OperationResult
		OperationResultType = 2,
		//FileListResult
		FileListResultType = 3,
		//FileTransInfo
		FileTransInfoType = 4,
		//FileTransData
		FileTransDataType = 5,
	};
	//获取typeid
	typeid_t getTypeId();
	//获取包内容
	void* getContentPtr();
	//获取内容长
	bytelen_t getContentByteLen();
	//设置typeid和内容（直接设置内容）
	Message& setContentAndTypeId(typeid_t typeId, bytelen_t byteLen, void* content);
	//设置typeid和内容（类型转换到数据包）
	Message& setContentAndTypeId(typeid_t typeId, ContentConvertable* content);
	//获取数据包（包括包头）
	void* getRawMessagePtr();
	//获取数据包（包括包头）的长度I（rawMsg.size()方式）
	bytelen_t getRawMessageByteLen();

	enum MessageStatus
	{
		MessageOk = 0,
		MessageImcomplete = 1,
		MessageCrcError = 2,
	};

	//检查数据包（包括包头是否正确）
	static MessageStatus checkRawMessage(void* pMsg, bytelen_t msgByteLen);
	MessageStatus isValidMessage();
private:
	//原始数据
	std::vector<uint8_t> rawMsg;
	//获取数据包（包括包头）的长度I（*((bytelen_t*)&rawMsg[sizeof(typeid_t)])）
	bytelen_t getContentByteLenInRawMsg();
	//读写帮助类
	friend class MessageReaderHelper;
	friend class MessageWriterHelper;
};

#define READWRITE_FLAG_FALED 0x1
#define READWRITE_FLAG_WRITE 0x2
#define READWRITE_FLAG_FINISHED 0x4

struct ReadWriteOperation
{
	//数据的起始地址
	void* dataStart;
	//数据的长度
	bytelen_t dataByteLen;
	//标志（READWRITE_FLAG_*）
	flags_t flags;
};

class MessageWriterHelper
{
	Message* message;
	bytelen_t curPos;
	flags_t flags;
public:
	MessageWriterHelper() : message(NULL), curPos(0), flags(0) {}
	//初始化写入的消息
	void initMessage(Message* msg);
	//获取下一个写入任务
	ReadWriteOperation getNextWriteOperation();
	//对getNextWriteTask的反馈，执行之后会刷新getNextWriteTask的返回值
	//返回值true代表完成
	bool writeOperationFeedback(bytelen_t writtenByteLen, bool failed);
	//获取要写入的Message的指针
	Message* getMessage();
	//获取当前的flags
	flags_t getFlags();
};

class MessageReaderHelper
{
	Message* message;
	bytelen_t curPos;
	flags_t flags;
public:
	MessageReaderHelper() : message(NULL), curPos(0), flags(0) {}
	//初始化要读取的Message，有内容会清空（注意这个Message是要被修改的）
	void initMessage(Message* msg);
	//获取下一个任务
	ReadWriteOperation getNextReadOperation();
	//对getNextReadTask的反馈，执行之后会刷新getNextWriteTask的返回值
	//返回值true代表完成或者数据出错
	bool readOperationFeedback(bytelen_t readLen, bool failed);
	//获取要写入的Message的指针
	Message* getMessage();
	//获取当前的flags
	flags_t getFlags();
};

enum FileOperations
{
	List = 1,
	Download = 2,
	Upload = 3,
	Delete = 4,
	Move = 5,
};
enum FileTypes
{
	SingleFile = 1,
	Directory = 2,
	Link = 3,
};
//文件操作请求
//原始数据包 结构：
//			verb
//			src（c风格宽字符串）
//			dest（c风格宽字符串）
struct FileOperationRequest : public ContentConvertable
{
	struct Verb
	{
		flags_t operation;
		flags_t fileType;
	public:
		Verb() : operation(FileOperations::List), fileType(FileTypes::SingleFile) {}
	};

	Verb verb;
	std::wstring src;
	std::wstring dest;

	virtual size_t getRawDataByteLen();
	virtual bool parseFromRawData(void* rawData, size_t byteLen);
	virtual void parseToRawData(void* rawData, size_t byteLen);
};
//操作结果（这个结构非常简单，不需要转换（ContentConvertable））
//原始数据包 结构：
//			operationResult
struct OperationResult
{
	enum OperationStatus
	{
		Success = 0,
		Failed = 1,
		Cancel = 2
	};
	flags_t operationResult;
};
//文件列表
//原始数据包 结构：
//定义如下原始数据布局：
//			FileInfoRaw
//			{
//				DWORD    dwFileAttributes;
//				DateTime creationTime;
//				DateTime lastAccessTime;
//				DateTime lastWriteTime;
//				DWORD    nFileSizeHigh;
//				DWORD    nFileSizeLow;
//				const WCHAR*    cFileName;				（C风格宽字符串）
//				const WCAHR*    cAlternateFileName;		（C风格宽字符串）
//			};
//则FileListResult的数据布局：
//			((bytelen_t)info.size())
//			FileInfoRaw[infos.size()]
struct FileListResult : ContentConvertable
{
	std::vector<FileInfo> infos;
	virtual bytelen_t getRawDataByteLen();
	virtual bool parseFromRawData(void* rawData, size_t byteLen);
	virtual void parseToRawData(void* rawData, size_t byteLen);
};
//文件传输信息（传输文件的第一个数据包，表示文件名，类型，大小）用于传输准备
struct FileTransInfo : ContentConvertable
{
	struct SizeAndType
	{
		filelen_t totalByteLen;
		flags_t fileType;
	} sizeAndType;
	std::wstring fileName;
	virtual bytelen_t getRawDataByteLen();
	virtual bool parseFromRawData(void* rawData, size_t byteLen);
	virtual void parseToRawData(void* rawData, size_t byteLen);
};
//文件传输数据（传输文件的类容）
struct FileTransData : ContentConvertable
{
	filelen_t startIndex;
	std::vector<uint8_t> data;
	virtual bytelen_t getRawDataByteLen();
	virtual bool parseFromRawData(void* rawData, size_t byteLen);
	virtual void parseToRawData(void* rawData, size_t byteLen);
};

#endif
