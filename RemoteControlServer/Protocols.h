#ifndef __PROTOCOLS_H
#define __PROTOCOLS_H

//#include "Crc.h"
#include "FileOperations.h"
#include "ScreenCapture.h"
#include <stdint.h>
#include <vector>
#include <list>
#include <string>

using bytelen_t = size_t;
using typeid_t = uint32_t;
using flags_t = uint32_t;
using CrcCode = uint32_t;

class ContentConvertable
{
public:
	// 获取转换数据包的长度
	virtual bytelen_t getRawDataByteLen() = 0;
	// 从数据包转换到类型
	virtual bool parseFromRawData(void* rawData, bytelen_t byteLen) = 0;
	// 转换到数据包
	virtual void parseToRawData(void* rawData, bytelen_t byteLen) = 0;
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
		//OperationAnswer
		OperationAnswerType = 2,
		//FileListResult
		FileListResultType = 3,
		//FileTransInfo
		FileOperationResponseType = 4,
		//FileTransData
		FileTransDataType = 5,
		//WinKernelInfo
		WinKernelInfoType = 6,
		//截图数据，没有直接对应的类，使用ScreenImageTransHelper解析
		ImageType = 7,
		//CursorPos
		CursorPosType = 8,
		//没有包体，代表发起远程控制
		RemoteControlRequest,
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
	Message& setContentAndTypeId(typeid_t typeId, ContentConvertable& content);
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
	//设置typeid
	void setTypeId(typeid_t id);
	void setContentByteLen(bytelen_t byteLen);
	//读写帮助类
	friend class MessageReadHelper;
	friend class MessageWriteHelper;
	//远程桌面的图像传输帮助类，用于把图像数据填充到Message对象
	friend class ScreenImageTransHelper;
};

enum ReadWriteFlags
{
	Failed = 0x1,
	Write = 0x2,
	Finished = 0x4,
};

enum ReadWriteFailedReason
{
	NoError = 0,
	CrcError = 1,
	Imcomplete = 2
};

struct ReadWriteOperation
{
	//数据的起始地址
	void* dataStart;
	//数据的长度
	bytelen_t dataByteLen;
	//标志（ReadWriteFlags）
	flags_t flags;
};

class MessageWriteHelper
{
	Message* message;
	bytelen_t curPos;
	flags_t flags;
	flags_t reason;
public:
	MessageWriteHelper() : message(NULL), curPos(0), flags(0) {}
	//初始化写入的消息
	void initMessage(Message& msg);
	//获取下一个写入任务
	ReadWriteOperation getNextWriteOperation();
	//对getNextWriteTask的反馈，执行之后会刷新getNextWriteTask的返回值
	//返回值true代表完成
	bool writeOperationFeedback(bytelen_t writtenByteLen, bool failed);
	//获取要写入的Message的指针
	Message* getMessage();
	//获取当前的flags
	flags_t getFlags();
	//获取错误原因
	flags_t getFailedReason();
};

class MessageReadHelper
{
	Message* message;
	bytelen_t curPos;
	flags_t flags;
	flags_t reason;
public:
	MessageReadHelper() : message(NULL), curPos(0), flags(0) {}
	//初始化要读取的Message，有内容会清空（注意这个Message是要被修改的）
	void initMessage(Message& msg);
	//获取下一个任务
	ReadWriteOperation getNextReadOperation();
	//对getNextReadTask的反馈，执行之后会刷新getNextWriteTask的返回值
	//返回值true代表完成或者数据出错
	bool readOperationFeedback(bytelen_t readLen, bool failed);
	//获取要写入的Message的指针
	Message* getMessage();
	//获取当前的flags
	flags_t getFlags();
	//获取错误原因
	flags_t getFailedReason();
};

void ReadAMessage(Message& msg, MessageReadHelper& recver, SOCKET clientSock);
void WriteAMessage(Message& msg, MessageWriteHelper& sender, SOCKET clientSock);


//文件操作请求
//原始数据包 结构：
//			verb
//			src（c风格宽字符串）
//			dest（c风格宽字符串）
struct FileOperationRequest : public ContentConvertable
{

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

	enum FileOperationFlags
	{
		ShowProgess = 0x1,
	};

	struct Verb
	{
		flags_t operation;
		flags_t fileType;
		//进度通知
		flags_t flags;
	public:
		Verb() : operation(FileOperations::List),
			fileType(FileTypes::SingleFile), flags(0) {}
	};

	Verb verb;
	std::wstring src;
	std::wstring dest;

	virtual bytelen_t getRawDataByteLen();
	virtual bool parseFromRawData(void* rawData, bytelen_t byteLen);
	virtual void parseToRawData(void* rawData, bytelen_t byteLen);
};
//操作结果（这个结构非常简单，不需要转换（ContentConvertable））
//原始数据包 结构：
//			operationResult
//			win32ErrCode
struct OperationAnswer
{
	enum OperationAnswers
	{
		Success = 0,
		Failed = 1,
		Cancel = 2,
		Retry = 3,
		Skip = 4,
	};
	flags_t operationAnswer;
	flags_t win32ErrCode;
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
	std::list<FileInfo> infos;
	virtual bytelen_t getRawDataByteLen();
	virtual bool parseFromRawData(void* rawData, bytelen_t byteLen);
	virtual void parseToRawData(void* rawData, bytelen_t byteLen);
};
//文件传输信息（传输文件的第一个数据包，表示文件名，类型，大小）用于传输准备
struct FileOperationResponse : ContentConvertable
{
	enum FileOperationResponseStatus
	{
		Ok = 0x0,
		Failed = 0x1,
		CanRetry = 0x2,
	};
	struct BasicInfoType
	{
		//进度通知
		flags_t status;
		flags_t directory;
		BasicInfoType() : status(FileOperationResponse::Ok), directory(0) {}
	} basicInfo;
	std::wstring fileName;
	virtual bytelen_t getRawDataByteLen();
	virtual bool parseFromRawData(void* rawData, bytelen_t byteLen);
	virtual void parseToRawData(void* rawData, bytelen_t byteLen);
};
//文件传输数据（传输文件的类容）
struct FileTransData : ContentConvertable
{
	filelen_t startIndex;
	std::vector<uint8_t> data;
	virtual bytelen_t getRawDataByteLen();
	virtual bool parseFromRawData(void* rawData, bytelen_t byteLen);
	virtual void parseToRawData(void* rawData, bytelen_t byteLen);
};
struct WinKernelInfo
{
	enum WinArch
	{
		UNKNOWN = 0,
		X86 = 1,
		X64 = 2,
		ARM32 = 3,
		ARM64 = 4,
		IA64 = 5
	};
	flags_t arch;
	uint32_t kernelMajorVer;
	uint32_t kernelMinorVer;
};
//截图图像数据帮助类
class ScreenImageTransHelper
{
public:
	static bool fillMessageWithImage(Message& msg, ScreenCapture& capturer);
	static bool getFrontInfoInMessage(Message& msg, int32_t* pWidth, int32_t* pHeight,
		int32_t* pX, int32_t* pY);
	static void* getImageRawDataInMessage(Message& msg, bytelen_t* pByteLen);
private:
	static uint8_t* messageAllocCallback(bytelen_t byteLen, void* param);
};
//鼠标位置
struct CursorPos
{
	uint32_t x;
	uint32_t y;
};

#endif
