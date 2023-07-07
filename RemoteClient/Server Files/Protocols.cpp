
#include "Protocols.h"
#include <cstring>

Message::typeid_t Message::getTypeId()
{
	if (rawMsg.size() > sizeof(typeid_t))
		return *((typeid_t*)&rawMsg[0]);
	else
		return MessageTypeIds::ReservedType;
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
	{
		rawMsg.clear();
	}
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

Message& Message::setContentAndTypeId(typeid_t typeId, ContentConvertable* content)
{
	if (content == NULL)
	{
		rawMsg.clear();
	}
	else
	{
		bytelen_t byteLen = content->getRawDataByteLen();
		rawMsg.resize(content->getRawDataByteLen() + sizeof(typeid_t) + sizeof(CrcCode) + sizeof(bytelen_t));
		memcpy(&rawMsg[0], &typeId, sizeof typeId);
		memcpy(&rawMsg[0] + sizeof typeId, &byteLen, sizeof byteLen);
		content->parseToRawData(&rawMsg[0] + sizeof typeId + sizeof byteLen, byteLen);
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
	flags |= (curPos == message->getRawMessageByteLen()) ? READWRITE_FLAG_FINISHED : 0;
	return flags & READWRITE_FLAG_FINISHED;
}

Message* MessageAsyncWriterHelper::getMessage()
{
	return message;
}

uint32_t MessageAsyncWriterHelper::getFlags()
{
	return flags;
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
	flags |= (curPos == (message->getContentByteLenInRawMsg() + sizeof(Message::bytelen_t) + sizeof(Message::typeid_t) + sizeof(CrcCode))) ? READWRITE_FLAG_FINISHED : 0;
	if (flags & READWRITE_FLAG_FINISHED && message->isValidMessage() != Message::MessageStatus::MessageOk)
	{
		flags &= ~(READWRITE_FLAG_FINISHED);
		flags |= READWRITE_FLAG_FALED;
	}
	return flags & READWRITE_FLAG_FINISHED || flags & READWRITE_FLAG_FALED;
}

Message* MessageAsyncReaderHelper::getMessage()
{
	return message;
}

uint32_t MessageAsyncReaderHelper::getFlags()
{
	return flags;
}

size_t FileOperationRequest::getRawDataByteLen()
{
	return (src.size() + 1) * sizeof src[0] + (dest.size() + 1) * sizeof dest[0]
		+ sizeof(Verb);
}

bool FileOperationRequest::parseFromRawData(void* rawData, size_t byteLen)
{
	if (rawData == NULL || byteLen < sizeof(Verb) + 2 * sizeof (std::wstring::value_type))
		return false;

	std::wstring::value_type* pEnd = (std::wstring::value_type*)(((uint8_t*)rawData) + byteLen - sizeof * pEnd);
	
	if (*pEnd != 0)
		return false;

	uint8_t* pByte = (uint8_t*)rawData;

	memcpy(&verb, pByte, sizeof verb);
	pByte += sizeof verb;

	size_t srcLen = std::wcslen((const wchar_t*)pByte);

	if (sizeof(Verb) + (srcLen + 1) * sizeof(std::wstring::value_type) == byteLen)
		return false;

	src = (const wchar_t*)pByte;
	pByte += (srcLen + 1) * sizeof(std::wstring::value_type);
	dest = (const wchar_t*)pByte;

	return true;
}

void FileOperationRequest::parseToRawData(void* rawData, size_t byteLen)
{
	if (rawData == NULL || byteLen < getRawDataByteLen())
		return;
	size_t srcByteLen = (src.size() + 1) * src[0];
	size_t destByteLen = (dest.size() + 1) * dest[0];
	memcpy(((uint8_t*)rawData) + sizeof verb, &verb, sizeof verb);
	memcpy(((uint8_t*)rawData) + sizeof verb, src.c_str(), srcByteLen);
	memcpy(((uint8_t*)rawData) + sizeof verb + srcByteLen, dest.c_str(), destByteLen);

}

void FileOperationRequest::getPartOfRawData(void* rawData, size_t byteIndex, size_t byteLen)
{
	if (rawData == NULL || !byteLen)
		return;

	while (byteLen)
	{
		Message::bytelen_t copyByteLen = 0;
		Message::bytelen_t byteOffset = 0;
		if (byteIndex < sizeof verb)
		{
			copyByteLen = sizeof verb - byteIndex;
			copyByteLen = copyByteLen < byteLen ? copyByteLen : byteLen;
			byteOffset = sizeof(Message::bytelen_t) - copyByteLen;
			memcpy(((uint8_t*)rawData) + byteIndex, ((uint8_t*)&verb) + byteOffset, copyByteLen);
			byteIndex = (src.size() + 1) * sizeof(std::wstring::value_type);
		}
		if (byteIndex < sizeof verb
			+ (src.size() + 1) * sizeof (std::wstring::value_type))
		{
			copyByteLen = sizeof verb
				+ (src.size() + 1) * sizeof(std::wstring::value_type)
				- byteIndex;
			copyByteLen = copyByteLen < byteLen ? copyByteLen : byteLen;
			byteOffset = sizeof(Message::bytelen_t) - copyByteLen;
			memcpy(((uint8_t*)rawData) + byteIndex, ((uint8_t*)src.c_str()) + byteOffset, copyByteLen);
			byteIndex = (src.size() + 1) * sizeof(std::wstring::value_type);
		}
		if (byteIndex < sizeof verb
			+ (src.size() + 1) * sizeof(std::wstring::value_type)
			+ (dest.size() - 1) * sizeof(std::wstring::value_type))
		{
			copyByteLen = sizeof verb
				+ (src.size() + 1) * sizeof(std::wstring::value_type)
				+ (dest.size() - 1) * sizeof(std::wstring::value_type) - byteIndex;
			copyByteLen = copyByteLen < byteLen ? copyByteLen : byteLen;
			byteOffset = sizeof(Message::bytelen_t) - copyByteLen;
			memcpy(((uint8_t*)rawData) + byteIndex, ((uint8_t*)src.c_str()) + byteOffset, copyByteLen);
			byteIndex = (dest.size() + 1) * sizeof(std::wstring::value_type);
		}

		byteLen -= copyByteLen;
	}
}

size_t FileListResult::getRawDataByteLen()
{
	return infos.size() * sizeof(FileInfo) + sizeof(Message::bytelen_t);
}

bool FileListResult::parseFromRawData(void* rawData, size_t byteLen)
{
	if(rawData == NULL || byteLen % sizeof(FileInfo) != sizeof(Message::bytelen_t))
		return false;

	infos.clear();

	Message::bytelen_t* itemCount =  (Message::bytelen_t*)rawData;
	if (*itemCount * sizeof infos[0] != byteLen - sizeof(Message::bytelen_t))
		return false;
	FileInfo* pInfo = (FileInfo*)(((uint8_t*)rawData) + sizeof(Message::bytelen_t));
	for (Message::bytelen_t index = 0; index < *itemCount; index++)
		infos.push_back(*(pInfo + index));
	return true;
}

void FileListResult::parseToRawData(void* rawData, size_t byteLen)
{
	if (rawData == NULL || byteLen < getRawDataByteLen())
		return;
	Message::bytelen_t itemCount = infos.size();
	memcpy(rawData, &itemCount, sizeof itemCount);
	memcpy(((uint8_t*)rawData) + sizeof(Message::bytelen_t), &infos[0], infos.size() * sizeof infos[0]);
}

void FileListResult::getPartOfRawData(void* rawData, size_t byteIndex, size_t byteLen)
{
	if (rawData == NULL || !byteLen)
		return;
	Message::bytelen_t itemCount = infos.size();
	while (byteLen)
	{
		Message::bytelen_t copyByteLen = 0;
		Message::bytelen_t byteOffset = 0;
		if(byteIndex < sizeof(Message::bytelen_t))
		{
			copyByteLen = sizeof(Message::bytelen_t) - byteIndex;\
			copyByteLen = copyByteLen < byteLen ? copyByteLen : byteLen;
			byteOffset = sizeof(Message::bytelen_t) - copyByteLen;
			memcpy(((uint8_t*)rawData) + byteIndex, ((uint8_t*)&itemCount) + byteOffset, copyByteLen);
			byteIndex = sizeof(Message::bytelen_t);
		}
		if (byteIndex < sizeof(Message::bytelen_t))
		{
			copyByteLen = sizeof(Message::bytelen_t) - byteIndex;
			copyByteLen = copyByteLen < byteLen ? copyByteLen : byteLen;
			byteOffset = sizeof(Message::bytelen_t) - copyByteLen;
			memcpy(((uint8_t*)rawData) + byteIndex, ((uint8_t*)&itemCount) + byteOffset, copyByteLen);
			byteIndex = sizeof(Message::bytelen_t);
		}
		byteLen -= copyByteLen;
	}
}
