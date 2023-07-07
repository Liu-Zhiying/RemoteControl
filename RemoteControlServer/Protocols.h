#ifndef __PROTOCOLS_H
#define __PROTOCOLS_H

#include "Crc.h"
#include "FileOperations.h"
#include <stdint.h>
#include <vector>
#include <string>



class ContentConvertable
{
public:
	virtual size_t getRawDataByteLen() = 0;
	virtual bool parseFromRawData(void* rawData, size_t byteLen) = 0;
	virtual void parseToRawData(void* rawData, size_t byteLen) = 0;
	virtual void getPartOfRawData(void* rawData, size_t byteIndex, size_t byteLen) = 0;
};

class Message
{
public:
	enum MessageTypeIds
	{
		ReservedType = 0,
		FileOperationRequestType = 1,
		PartDataType = 2,
		OperationResultType = 3,
		FileListResultType = 4,
		FileTransDataType = 5,
	};
	using bytelen_t = uint64_t;
	using typeid_t = uint32_t;
	typeid_t getTypeId();
	void* getContentPtr();
	bytelen_t getContentByteLen();
	Message& setContentAndTypeId(typeid_t typeId, bytelen_t byteLen, void* content);
	Message& setContentAndTypeId(typeid_t typeId, ContentConvertable* content);
	void* getRawMessagePtr();
	bytelen_t getRawMessageByteLen();

	enum MessageStatus
	{
		MessageOk = 0,
		MessageImcomplete = 1,
		MessageCrcError = 2,
	};

	static MessageStatus checkRawMessage(void* pMsg, bytelen_t msgByteLen);
	MessageStatus isValidMessage();
private:
	std::vector<uint8_t> rawMsg;
	bytelen_t getContentByteLenInRawMsg();
	friend class MessageAsyncReaderHelper;
	friend class MessageAsyncWriterHelper;
};

#define READWRITE_FLAG_FALED 0x1
#define READWRITE_FLAG_WRITE 0x2
#define READWRITE_FLAG_FINISHED 0x4

struct ReadWriteTask
{
	void* dataStart;
	Message::bytelen_t dataByteLen;
	uint32_t flags;
};

class MessageAsyncWriterHelper
{
	Message* message;
	Message::bytelen_t curPos;
	uint32_t flags;
public:
	MessageAsyncWriterHelper() : message(NULL), curPos(0), flags(0) {}
	void initMessage(Message* msg);
	ReadWriteTask getNextWriteTask();
	bool writeTaskFeedback(Message::bytelen_t writtenByteLen, bool failed);
	Message* getMessage();
	uint32_t getFlags();
};

class MessageAsyncReaderHelper
{
	Message* message;
	Message::bytelen_t curPos;
	uint32_t flags;
public:
	MessageAsyncReaderHelper() : message(NULL), curPos(0), flags(0) {}
	void initMessage(Message* msg);
	ReadWriteTask getNextReadTask();
	bool readTaskFeedback(Message::bytelen_t readLen, bool failed);
	Message* getMessage();
	uint32_t getFlags();
};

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
	struct Verb
	{
		uint32_t operation;
		uint32_t fileType;
	public:
		Verb() : operation(FileOperations::List), fileType(FileTypes::SingleFile) {}
	};

	Verb verb;
	std::wstring src;
	std::wstring dest;

	virtual size_t getRawDataByteLen();
	virtual bool parseFromRawData(void* rawData, size_t byteLen);
	virtual void parseToRawData(void* rawData, size_t byteLen);
	virtual void getPartOfRawData(void* rawData, size_t byteIndex, size_t byteLen);
};

template<size_t T>
struct PartData
{
	enum DataFlags
	{
		FINISHED = 0x1
	};
	Message::typeid_t typeId;
	Message::bytelen_t byteLen;
	DataFlags flags;
	uint8_t data[T];
};

struct OperationResult
{
	uint32_t operationResult;
};

struct FileListResult : ContentConvertable
{
	std::vector<FileInfo> infos;
	virtual size_t getRawDataByteLen();
	virtual bool parseFromRawData(void* rawData, size_t byteLen);
	virtual void parseToRawData(void* rawData, size_t byteLen);
	virtual void getPartOfRawData(void* rawData, size_t byteIndex, size_t byteLen);
};

#endif
