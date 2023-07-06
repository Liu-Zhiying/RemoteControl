#ifndef __PROTOCOLS_H
#define __PROTOCOLS_H

#include "Crc.h"
#include <stdint.h>
#include <vector>

class Message
{
public:
	using bytelen_t = uint64_t;
	using typeid_t = uint32_t;
	typeid_t getTypeId();
	void* getContentPtr();
	bytelen_t getContentByteLen();
	Message& setContentAndTypeId(typeid_t typeId, bytelen_t byteLen, void* content);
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
	void initMessage(Message* msg);
	ReadWriteTask getNextWriteTask();
	bool writeTaskFeedback(Message::bytelen_t writtenByteLen, bool failed);
	Message* getMessage();
};

class MessageAsyncReaderHelper
{
	Message* message;
	Message::bytelen_t curPos;
	uint32_t flags;
public:
	void initMessage(Message* msg);
	ReadWriteTask getNextReadTask();
	bool readTaskFeedback(Message::bytelen_t readLen, bool failed);
	Message* getMessage();
};

enum MessageTypeIds
{

};

#endif
