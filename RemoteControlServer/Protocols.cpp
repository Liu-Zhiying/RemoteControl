#include "Protocols.h"

Message::typeid_t Message::getTypeId()
{
	if (rawMsg.size() > sizeof(typeid_t))
		return *((typeid_t*)&rawMsg[0]);
	else
		return MessageTypeIds::RESERVED_TYPE;
}

void* Message::getContentPtr()
{
	if (rawMsg.size() > sizeof(typeid_t) + sizeof(bytelen_t))
		return (&rawMsg[0] + sizeof(typeid_t) + sizeof(bytelen_t));
	else
		return NULL;
}

Message::bytelen_t Message::getContentByteLen()
{
	return (rawMsg.size() > (sizeof(typeid_t) + sizeof(bytelen_t) + sizeof(CrcCode)))
		? (rawMsg.size() - sizeof(typeid_t) - sizeof(bytelen_t) - sizeof(CrcCode)) : 0;
}

Message& Message::setContentAndTypeId(typeid_t typeId, bytelen_t byteLen, void* content)
{
	if (content == NULL || !byteLen)
		rawMsg.clear();
	else
	{
		rawMsg.resize(sizeof(typeid_t) + sizeof(bytelen_t) + byteLen + sizeof(CrcCode));
		memcpy(&rawMsg[0], &typeId, sizeof typeId);
		memcpy(&rawMsg[0] + sizeof typeId, &byteLen, sizeof byteLen);
		memcpy(&rawMsg[0] + sizeof typeId + sizeof byteLen, content, byteLen);
		CrcCode crcCode = 0;
		GenCrcCode(&rawMsg[0], sizeof(typeid_t) + sizeof(bytelen_t) + byteLen, CrcType::CRC32, &crcCode);
		memcpy(&rawMsg[0] + sizeof typeId + sizeof byteLen + byteLen, &crcCode, sizeof crcCode);
	}
	return *this;
}

void* Message::getRawMessagePtr()
{
	if (rawMsg.size() >= sizeof(typeid_t))
		return &rawMsg[0];
	else
		return NULL;
}

Message::bytelen_t Message::getRawMessageByteLen()
{
	return rawMsg.size();
}

Message::MessageStatus Message::checkRawMessage(void* pMsg, bytelen_t msgByteLen)
{
	if (pMsg == NULL || msgByteLen < sizeof(typeid_t) + sizeof(bytelen_t))
		return MessageStatus::MessageImcomplete;
	bytelen_t contentLen = *((bytelen_t*)(((uint8_t*)pMsg) + sizeof(typeid_t)));
	if (contentLen != msgByteLen - sizeof(typeid_t) - sizeof(bytelen_t) - sizeof(CrcCode))
		return MessageStatus::MessageImcomplete;
	CrcCode crcCode = *((CrcCode*)(((uint8_t*)pMsg) + msgByteLen - sizeof(CrcCode)));
	CrcCode crcCodeCal = 0;
	GenCrcCode(pMsg, msgByteLen - sizeof(CrcCode), CrcType::CRC32, &crcCodeCal);
	return !(crcCode ^= crcCodeCal) ? MessageStatus::MessageOk : MessageStatus::MessageCrcError;
}

Message::MessageStatus Message::isValidMessage()
{
	return checkRawMessage(&rawMsg[0], rawMsg.size());
}

Message::bytelen_t Message::getContentByteLenInRawMsg()
{
	return *((bytelen_t*)&rawMsg[sizeof(typeid_t)]);
}

void MessageAsyncWriterHelper::initMessage(Message* msg)
{
	flags |= READWRITE_FLAG_WRITE;
	if (msg == NULL)
		flags |= READWRITE_FLAG_FALED;
	curPos = 0;
	message = msg;
}

ReadWriteTask MessageAsyncWriterHelper::getNextWriteTask()
{
	ReadWriteTask info = {};

	if (curPos < sizeof(Message::typeid_t) + sizeof(Message::bytelen_t))
		info.dataByteLen = sizeof(Message::typeid_t) + sizeof(Message::bytelen_t) - curPos;
	else if (curPos < message->rawMsg.size() - sizeof(CrcCode))
		info.dataByteLen = message->getRawMessageByteLen() - sizeof(CrcCode) - curPos;
	else
		info.dataByteLen = message->getRawMessageByteLen() - curPos;

	info.dataStart = ((uint8_t*)message->getRawMessagePtr()) + curPos;
	info.flags = flags;
	return info;
}

bool MessageAsyncWriterHelper::writeTaskFeedback(Message::bytelen_t writtenByteLen, bool failed)
{
	curPos += writtenByteLen;
	flags |= failed ? READWRITE_FLAG_FALED : 0;
	flags |= curPos == message->getRawMessageByteLen();
	return flags & READWRITE_FLAG_FINISHED;
}

Message* MessageAsyncWriterHelper::getMessage()
{
	return message;
}

void MessageAsyncReaderHelper::initMessage(Message* msg)
{
	flags = 0;
	if (msg == NULL)
		flags |= READWRITE_FLAG_FALED;
	else
		msg->rawMsg.clear();
	curPos = 0;
	message = msg;
}

ReadWriteTask MessageAsyncReaderHelper::getNextReadTask()
{
	ReadWriteTask info = {};

	if (!message->getRawMessageByteLen())
		message->rawMsg.resize(sizeof(Message::typeid_t) + sizeof(Message::bytelen_t));
	else if (message->getRawMessageByteLen() == sizeof(Message::typeid_t) + sizeof(Message::bytelen_t)
		&& curPos == message->getRawMessageByteLen())
		message->rawMsg.resize(message->getRawMessageByteLen() + message->getContentByteLenInRawMsg() + sizeof(CrcCode));

	if (curPos < sizeof(Message::typeid_t) + sizeof(Message::bytelen_t))
		info.dataByteLen = sizeof(Message::typeid_t) + sizeof(Message::bytelen_t) - curPos;
	else if (curPos < message->rawMsg.size() - sizeof(CrcCode))
		info.dataByteLen = message->getRawMessageByteLen() - sizeof(CrcCode) - curPos;
	else
		info.dataByteLen = message->getRawMessageByteLen() - curPos;

	info.dataStart = ((uint8_t*)message->getRawMessagePtr()) + curPos;
	info.flags = flags;
	
	return info;
}

bool MessageAsyncReaderHelper::readTaskFeedback(Message::bytelen_t readLen, bool failed)
{
	curPos += readLen;
	flags |= failed ? READWRITE_FLAG_FALED : 0;
	flags |= curPos == message->getRawMessageByteLen();
	return flags & READWRITE_FLAG_FINISHED;
}

Message* MessageAsyncReaderHelper::getMessage()
{
	return message;
}
