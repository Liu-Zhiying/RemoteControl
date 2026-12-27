#ifndef __PROTOCOLS_H
#define __PROTOCOLS_H

//#include "Crc.h"
//#include "FileOperations.h"
#include "DateTime.h"
#include <Windows.h>
#include <stdint.h>
#include <vector>
#include <list>
#include <string>
#include <string.h>

using filelen_t = uint64_t;
using bytelen_t = uint64_t;
using typeid_t = uint32_t;
using flags_t = uint32_t;
using crc32_t = uint32_t;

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

//可转换数据基类
class ContentConvertable
{
public:
	virtual typeid_t getTypeId() const = 0;
	// 获取转换数据包的长度
	virtual bytelen_t getRawDataByteLen() const = 0;
	// 从数据包转换到类型
	virtual bool parseFromRawData(void* rawData, bytelen_t byteLen) = 0;
	// 转换到数据包
	virtual void parseToRawData(void* rawData, bytelen_t byteLen) const = 0;
};

template<typename... Types>
using VOID_TRAIT = void;

template<typename Type, typename Enable = void>
class IsContentConvertableType
{
public:
	static constexpr bool Value()
	{
		return false;
	}
};

template<typename Type>
class IsContentConvertableType<Type, VOID_TRAIT<decltype(static_cast<ContentConvertable*>((Type*)NULL))>>
{
public:
	static constexpr bool Value()
	{
		return true;
	} 
};

class EncryptoedData;

//Message
//原始数据包结构：
//		typeid_t typeId;
//		bytelen_t byteLen;
//		byte data[byteLen];
//		CrcCode crcCode;

class Message
{
	//包头长度
	static const bytelen_t msgHeaderLen = sizeof(flags_t) + sizeof(bytelen_t);
	//包尾长度
	static const bytelen_t msgTailLen = sizeof(crc32_t);

public:
	enum MessageTypeIds
	{
		//空类型
		MT_ReservedType = 0,
		//FileOperationRequest 
		MT_FileOperationRequestType = 1,
		//OperationAnswer
		MT_OperationAnswerType = 2,
		//FileListResult
		MT_FileListResultType = 3,
		//FileTransInfo
		MT_FileOperationResponseType = 4,
		//FileTransData
		MT_FileTransDataType = 5,
		//WinKernelInfo
		MT_WinKernelInfoType = 6,
		//截图数据，没有直接对应的类，使用ScreenImageTransHelper解析
		MT_ImageType = 7,
		//CursorPos
		MT_CursorPosType = 8,
		//没有包体，代表发起远程控制
		MT_RemoteControlRequest = 9,
		//鼠标按键事件
		MT_MouseButtonInfo = 10,
		//字符输入事件
		MT_CharInputInfo = 11,
		//键盘事件
		MT_VirtualKeyInfo = 12,
		//加密数据包
		MT_EncryptoedData = 13
	};
	//获取typeid
	typeid_t getTypeId();
	//获取包内容和包长度
	bytelen_t getContentByteLen();
	uint8_t* getContentPtr();
	//获取Crc代码
	bool getCrc32Code(crc32_t& crcCode);

	//设置typeid和内容（类型转换到数据包）
	template<typename DataType>
	void setContentAndTypeId(const DataType& content)
	{
		if constexpr (IsContentConvertableType<DataType>::Value())
		{
			bytelen_t contentLen = content.getRawDataByteLen();
			setContentByteLen(contentLen);
			content.parseToRawData(getContentPtr(), contentLen);
			setTypeId(content.getTypeId());
			setCrc32();
		}
		else
		{
			const size_t contentLen = sizeof content;
			setContentByteLen(contentLen);
			setTypeId(content.getTypeId());
			memcpy(getContentPtr(), &content, contentLen);
			setCrc32();
		}
	}

	void setTypeIdAndEmptyContent(typeid_t typeId);

	enum MessageStatus
	{
		MS_MessageOk = 0,
		MS_MessageImcomplete= 1,
		MS_MessageCrcError = 2,
	};

	//检查数据包（包括包头是否正确）
	static MessageStatus checkRawMessage(void* pMsg, bytelen_t msgByteLen);
	MessageStatus isValidMessage();
private:
	//原始数据
	std::vector<uint8_t> rawMsg;
	//获取数据包（包括包头）的长度I（*((bytelen_t*)&rawMsg[sizeof(typeid_t)])）
	bytelen_t getContentByteLenInRawMsg();
	//获取原始数据包的长度（rawMsg.size()）
	bytelen_t getRawMessageByteLen() { return rawMsg.size(); }
	void setContentByteLen(bytelen_t rawMsgLen);
	uint8_t* getRawMessagePtr() { return rawMsg.data(); }
	//设置typeid
	bool setTypeId(typeid_t typeId);
	//设置crc32代码
	bool setCrc32();

	//读写帮助类
	friend class MessageReadHelper;
	friend class MessageWriteHelper;
	//远程桌面的图像传输帮助类，用于把图像数据填充到Message对象
	friend class ScreenImageTransHelper;
	friend class EncryptoedData;
};

enum ReadWriteFlags
{
	RWF_Failed = 0x1,
	RWF_Write = 0x2,
	RWF_Finished = 0x4,
};

enum ReadWriteFailedReason
{
	RWFR_NoError = 0,
	RWFR_CrcError = 1,
	RWFR_Imcomplete = 2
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
	MessageWriteHelper() : message(NULL), curPos(0), flags(0), reason(ReadWriteFailedReason::RWFR_NoError) {}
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
	MessageReadHelper() : message(NULL), curPos(0), flags(0), reason(ReadWriteFailedReason::RWFR_NoError) {}
	//初始化要读取的Message，有内容会清空（注意这个Message是要被修改的）
	void initMessage(Message& msg);
	//获取下一个任务
	ReadWriteOperation getNextReadOperation();
	//对getNextReadTask的反馈，执行之后会刷新getNextWriteTask的返回值
	//返回值true代表完成或者数据出错
	bool readOperationFeedback(bytelen_t readLen, bool failed);
	//获取要写入的Message的指针
	Message* getMessage() { return message; }
	//获取当前的flags
	flags_t getFlags() { return flags; }
	//获取错误原因
	flags_t getFailedReason() { return reason; }
};

//文件操作请求
//原始数据包 结构：
//			verb
//			src（c风格宽字符串）
//			dest（c风格宽字符串）
struct FileOperationRequest : public ContentConvertable
{

	enum FileOperations
	{
		FO_List= 1,
		FO_Download = 2,
		FO_Upload = 3,
		FO_Delete = 4,
		FO_Move = 5,
		FO_Copy = 6,
		FO_Rename = 7,
		FO_Create = 8,
	};

	enum FileTypes
	{
		FT_SingleFile = 1,
		FT_Directory = 2,
		FT_Link = 3,
	};

	enum FileOperationFlags
	{
		FOF_ShowProgess = 0x1,
	};

	struct Verb
	{
		flags_t operation;
		flags_t fileType;
		//进度通知
		flags_t flags;
	public:
		Verb() : operation(FileOperations::FO_List),
			fileType(FileTypes::FT_SingleFile), flags(0) {}
	};

	Verb verb;
	std::wstring src;
	std::wstring dest;

	virtual bytelen_t getRawDataByteLen() const override;
	virtual bool parseFromRawData(void* rawData, bytelen_t byteLen) override;
	virtual void parseToRawData(void* rawData, bytelen_t byteLen) const override;
	virtual typeid_t getTypeId() const override
	{ 
		return Message::MessageTypeIds::MT_FileOperationRequestType; 
	}
};

//操作结果（这个结构非常简单，不需要转换（ContentConvertable））
//原始数据包 结构：
//			operationResult
//			win32ErrCode
struct OperationAnswer
{
	enum OperationAnswers
	{
		OA_Success = 0,
		OA_Failed = 1,
		OA_Cancel = 2,
		OA_Retry = 3,
		OA_Skip = 4,
	};
	flags_t operationAnswer;
	flags_t win32ErrCode;

	OperationAnswer() : operationAnswer(OA_Success), win32ErrCode(ERROR_SUCCESS) {}
	virtual typeid_t getTypeId() const
	{ 
		return Message::MessageTypeIds::MT_OperationAnswerType; 
	}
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
	virtual bytelen_t getRawDataByteLen() const;
	virtual bool parseFromRawData(void* rawData, bytelen_t byteLen) override;
	virtual void parseToRawData(void* rawData, bytelen_t byteLen) const override;
	virtual typeid_t getTypeId() const override
	{
		return Message::MessageTypeIds::MT_FileListResultType;
	}
};
//文件传输信息（传输文件的第一个数据包，表示文件名，类型，大小）用于传输准备
struct FileOperationResponse : ContentConvertable
{
	enum FileOperationResponseStatus
	{
		FORS_Ok = 0x0,
		FORS_Failed = 0x1,
		FORS_CanRetry = 0x2,
		FORS_Rewrite = 0x4,
		FORS_RemoveSource = 0x8
	};
	struct BasicInfoType
	{
		//进度通知
		flags_t status;
		flags_t directory;
		BasicInfoType() : status(FileOperationResponse::FORS_Ok), directory(0) {}
	} basicInfo;
	std::wstring sourceFileName;
	std::wstring destnationFileName;
	virtual bytelen_t getRawDataByteLen() const override;
	virtual bool parseFromRawData(void* rawData, bytelen_t byteLen) override;
	virtual void parseToRawData(void* rawData, bytelen_t byteLen) const override;
	virtual typeid_t getTypeId() const override
	{
		return Message::MessageTypeIds::MT_FileOperationResponseType;
	}
};
//文件传输数据（传输文件的类容）
struct FileTransData : ContentConvertable
{
	enum FileTransFlags
	{
		FTF_Directory = 0x1,
		FTF_ItemTransEnd = 0x2,
		FTF_TransEnd = 0x4
	};

	flags_t flags;
	filelen_t startIndex;
	//FTF_TransEnd时是win32错误代码
	filelen_t fileLen;
	std::wstring filePath;
	std::vector<uint8_t> data;

	FileTransData() : startIndex(0), flags(0) {}

	virtual bytelen_t getRawDataByteLen() const override;
	virtual bool parseFromRawData(void* rawData, bytelen_t byteLen) override;
	virtual void parseToRawData(void* rawData, bytelen_t byteLen) const override;
	virtual typeid_t getTypeId() const override
	{
		return Message::MessageTypeIds::MT_FileTransDataType;
	}
};
struct WinKernelInfo
{
	enum WinArch
	{
		WA_UNKNOWN = 0,
		WA_X86 = 1,
		WA_X64 = 2,
		WA_ARM32 = 3,
		WA_ARM64 = 4,
		WA_IA64 = 5
	};
	flags_t arch;
	uint32_t kernelMajorVer;
	uint32_t kernelMinorVer;

	WinKernelInfo() : arch(WA_UNKNOWN), kernelMajorVer(0), kernelMinorVer(0) {}
	virtual typeid_t getTypeId() const
	{
		return Message::MessageTypeIds::MT_WinKernelInfoType;
	}
};

//鼠标位置
struct CursorPos
{
	uint32_t x;
	uint32_t y;

	CursorPos() : x(0), y(0) {}
	virtual typeid_t getTypeId() const
	{
		return Message::MessageTypeIds::MT_CursorPosType;
	}
};

struct MouseButtonInfo
{
	uint32_t lButtonDown : 1;
	uint32_t lButtonUp : 1;
	uint32_t mButtonDown : 1;
	uint32_t mButtonUp : 1;
	uint32_t rButtonDown : 1;
	uint32_t rButtonUp : 1;

	uint32_t lButtonDbClick : 1;
	uint32_t mButtonDbClick : 1;
	uint32_t rButtonDbClick : 1;

	MouseButtonInfo() : lButtonDown(0), lButtonUp(0), mButtonDown(0), mButtonUp(0), rButtonDown(0), rButtonUp(0),
						lButtonDbClick(0), mButtonDbClick(0), rButtonDbClick(0)
	{}
	virtual typeid_t getTypeId() const
	{
		return Message::MessageTypeIds::MT_MouseButtonInfo;
	}
};

struct CharInputInfo
{
	unsigned int _char;
	unsigned int count;

	CharInputInfo() : _char(0), count(0)
	{}

	virtual typeid_t getTypeId() const
	{
		return Message::MessageTypeIds::MT_CharInputInfo;
	}
};


struct VirtualKeyInfo
{
	// Win32 VK Code
	unsigned int vkCode;
	unsigned int count;
	unsigned int isKeyDown : 1;
	unsigned int isKeyUp : 1;

	VirtualKeyInfo() : vkCode(0), count(0), isKeyDown(0), isKeyUp(0)
	{}

	virtual typeid_t getTypeId() const
	{
		return Message::MessageTypeIds::MT_VirtualKeyInfo;
	}
};

class EncryptoedData : public ContentConvertable
{
	//12 Bytes IV + encryptoed data bytes
	std::vector<uint8_t> rawData;

public:
	bool encryptoMessage(Message& message, const std::wstring& key);
	bool decryptoMessage(Message& message, const std::wstring& key);

	virtual typeid_t getTypeId() const
	{
		return Message::MessageTypeIds::MT_EncryptoedData;
	}
	// 获取转换数据包的长度
	virtual bytelen_t getRawDataByteLen() const
	{
		return rawData.size();
	}
	// 转换到数据包
	virtual void parseToRawData(void* rawData, bytelen_t byteLen) const;
	// 从数据包转换到类型
	virtual bool parseFromRawData(void* rawData, bytelen_t byteLen);
};

#endif
