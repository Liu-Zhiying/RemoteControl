#include "Protocols.h"
#include <cstring>

typeid_t Message::getTypeId()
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

bytelen_t Message::getContentByteLen()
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

bytelen_t Message::getRawMessageByteLen()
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

bytelen_t Message::getContentByteLenInRawMsg()
{
	return rawMsg.size() >= sizeof(bytelen_t) + sizeof(typeid_t)
		? *((bytelen_t*)&rawMsg[sizeof(typeid_t)]) : 0;
}

void MessageWriterHelper::initMessage(Message* msg)
{
	flags |= READWRITE_FLAG_WRITE;
	if (msg == NULL)
		flags |= READWRITE_FLAG_FALED;
	curPos = 0;
	message = msg;
}

ReadWriteOperation MessageWriterHelper::getNextWriteOperation()
{
	ReadWriteOperation info = {};

	if (curPos < sizeof(typeid_t) + sizeof(bytelen_t))
		info.dataByteLen = sizeof(typeid_t) + sizeof(bytelen_t) - curPos;
	else if (curPos < message->rawMsg.size() - sizeof(CrcCode))
		info.dataByteLen = message->getRawMessageByteLen() - sizeof(CrcCode) - curPos;
	else
		info.dataByteLen = message->getRawMessageByteLen() - curPos;

	info.dataStart = ((uint8_t*)message->getRawMessagePtr()) + curPos;
	info.flags = flags;
	return info;
}

bool MessageWriterHelper::writeOperationFeedback(bytelen_t writtenByteLen, bool failed)
{
	curPos += writtenByteLen;
	flags |= failed ? READWRITE_FLAG_FALED : 0;
	flags |= (curPos == message->getRawMessageByteLen()) ? READWRITE_FLAG_FINISHED : 0;
	return flags & READWRITE_FLAG_FINISHED;
}

Message* MessageWriterHelper::getMessage()
{
	return message;
}

flags_t MessageWriterHelper::getFlags()
{
	return flags;
}

void MessageReaderHelper::initMessage(Message* msg)
{
	flags = 0;
	if (msg == NULL)
		flags |= READWRITE_FLAG_FALED;
	else
		msg->rawMsg.clear();
	curPos = 0;
	message = msg;
}

ReadWriteOperation MessageReaderHelper::getNextReadOperation()
{
	ReadWriteOperation info = {};

	if (!message->getRawMessageByteLen())
		message->rawMsg.resize(sizeof(typeid_t) + sizeof(bytelen_t));
	else if (message->getRawMessageByteLen() == sizeof(typeid_t) + sizeof(bytelen_t)
		&& curPos == message->getRawMessageByteLen())
		message->rawMsg.resize(message->getRawMessageByteLen() + message->getContentByteLenInRawMsg() + sizeof(CrcCode));

	if (curPos < sizeof(typeid_t) + sizeof(bytelen_t))
		info.dataByteLen = sizeof(typeid_t) + sizeof(bytelen_t) - curPos;
	else if (curPos < message->rawMsg.size() - sizeof(CrcCode))
		info.dataByteLen = message->getRawMessageByteLen() - sizeof(CrcCode) - curPos;
	else
		info.dataByteLen = message->getRawMessageByteLen() - curPos;

	info.dataStart = ((uint8_t*)message->getRawMessagePtr()) + curPos;
	info.flags = flags;

	return info;
}

bool MessageReaderHelper::readOperationFeedback(bytelen_t readLen, bool failed)
{
	curPos += readLen;
	flags |= failed ? READWRITE_FLAG_FALED : 0;
	flags |= (curPos == (message->getContentByteLenInRawMsg() + sizeof(bytelen_t) + sizeof(typeid_t) + sizeof(CrcCode))) ? READWRITE_FLAG_FINISHED : 0;
	if (flags & READWRITE_FLAG_FINISHED && message->isValidMessage() != Message::MessageStatus::MessageOk)
	{
		flags &= ~(READWRITE_FLAG_FINISHED);
		flags |= READWRITE_FLAG_FALED;
	}
	return flags & READWRITE_FLAG_FINISHED || flags & READWRITE_FLAG_FALED;
}

Message* MessageReaderHelper::getMessage()
{
	return message;
}

flags_t MessageReaderHelper::getFlags()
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
	if (rawData == NULL || byteLen < sizeof(Verb) + 2 * sizeof(std::wstring::value_type))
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
	size_t srcByteLen = (src.size() + 1) * sizeof src[0];
	size_t destByteLen = (dest.size() + 1) * sizeof dest[0];
	memcpy(((uint8_t*)rawData), &verb, sizeof verb);
	memcpy(((uint8_t*)rawData) + sizeof verb, src.c_str(), srcByteLen);
	memcpy(((uint8_t*)rawData) + sizeof verb + srcByteLen, dest.c_str(), destByteLen);

}

bytelen_t FileListResult::getRawDataByteLen()
{
	size_t result = sizeof(bytelen_t);
	for (FileInfo& info : infos)
	{
		result += sizeof info - sizeof info.cFileName - sizeof info.cAlternateFileName;
		result += (std::wcslen(info.cFileName) + 1) * sizeof(info.cFileName[0]);
		result += (std::wcslen(info.cAlternateFileName) + 1) * sizeof(info.cAlternateFileName[0]);
	}
	return result;
}

bool FileListResult::parseFromRawData(void* rawData, size_t byteLen)
{
	if (rawData == NULL || !byteLen)
		return false;

	infos.clear();

	const size_t directCopyByteLen = sizeof infos[0] - sizeof infos[0].cFileName - sizeof infos[0].cAlternateFileName;
	bytelen_t* itemCount = (bytelen_t*)rawData;

	FileInfo* pInfo = (FileInfo*)(((uint8_t*)rawData) + sizeof(bytelen_t));
	FileInfo info = {};

	for (bytelen_t index = 0; index < *itemCount; index++)
	{
		memcpy(&info, pInfo, directCopyByteLen);

		WCHAR* pwszFileName = (WCHAR*)(((uint8_t*)pInfo) + directCopyByteLen);
		size_t strCharCount = std::wcslen(pwszFileName);
		memcpy(info.cFileName, pwszFileName, (strCharCount + 1) * sizeof info.cFileName[0]);
		pwszFileName += strCharCount + 1;

		strCharCount = std::wcslen(pwszFileName);
		memcpy(info.cAlternateFileName, pwszFileName, (strCharCount + 1) * sizeof info.cAlternateFileName[0]);
		pwszFileName += strCharCount + 1;
		pInfo = (FileInfo*)pwszFileName;

		infos.push_back(info);
	}
	return true;
}

void FileListResult::parseToRawData(void* rawData, size_t byteLen)
{
	if (rawData == NULL || byteLen < getRawDataByteLen())
		return;

	const size_t directCopyByteLen = sizeof infos[0] - sizeof infos[0].cFileName - sizeof infos[0].cAlternateFileName;
	bytelen_t itemCount = infos.size();
	bytelen_t passedByteLen = sizeof itemCount;
	memcpy(rawData, &itemCount, sizeof itemCount);
	for (FileInfo& info : infos)
	{
		memcpy(((uint8_t*)rawData) + passedByteLen, &info, directCopyByteLen);
		passedByteLen += directCopyByteLen;

		size_t charCount = std::wcslen(info.cFileName);
		memcpy(((uint8_t*)rawData) + passedByteLen, info.cFileName, (charCount + 1) * sizeof info.cFileName[0]);

		passedByteLen += (charCount + 1) * sizeof info.cFileName[0];

		charCount = std::wcslen(info.cAlternateFileName);
		memcpy(((uint8_t*)rawData) + passedByteLen, info.cAlternateFileName, (charCount + 1) * sizeof info.cFileName[0]);

		passedByteLen += (charCount + 1) * sizeof info.cFileName[0];
	}

}

bytelen_t FileTransData::getRawDataByteLen()
{
	return sizeof (bytelen_t) * 2 + data.size() * data[0];
}

bool FileTransData::parseFromRawData(void* rawData, size_t byteLen)
{
	if (rawData == NULL || byteLen < sizeof startIndex + sizeof(bytelen_t))
		return false;

	bytelen_t dataByteLen = *((bytelen_t*)(((filelen_t*)byteLen) + 1));
	if (dataByteLen > byteLen - sizeof(filelen_t) + sizeof (bytelen_t))
		return false;

	startIndex = *(filelen_t*)byteLen;

	uint8_t* pData = (uint8_t*)rawData + byteLen - dataByteLen;
	bytelen_t index = 0;
	for (index = 0; index < dataByteLen; index++)
		data.push_back(pData[index]);

	return true;
}

void FileTransData::parseToRawData(void* rawData, size_t byteLen)
{
	if (rawData == NULL || byteLen < getRawDataByteLen())
		return;

	memcpy(rawData, &startIndex, sizeof startIndex);
	bytelen_t dataByteLen = data.size();
	memcpy(((bytelen_t*)rawData) + 1, &dataByteLen, sizeof dataByteLen);

	uint8_t* pDest = (uint8_t*)rawData + sizeof(bytelen_t) * 2;
	memcpy(pDest, &data[0], data.size());
}

bytelen_t FileTransInfo::getRawDataByteLen()
{
	return sizeof sizeAndType + fileName.size() * sizeof fileName[0];
}

bool FileTransInfo::parseFromRawData(void* rawData, size_t byteLen)
{
	if (rawData == NULL || byteLen <= sizeof sizeAndType)
		return false;
	
	wchar_t* pFileNameEnd = ((wchar_t*)(((uint8_t*)rawData) + byteLen)) - 1;

	if (!(*pFileNameEnd))
		return false;

	sizeAndType = *((SizeAndType*)rawData);
	fileName = ((wchar_t*)(((uint8_t*)rawData) + sizeof sizeAndType));

	return true;
}

void FileTransInfo::parseToRawData(void* rawData, size_t byteLen)
{
	if (rawData == NULL || byteLen < getRawDataByteLen())
		return;
	memcpy(rawData, &sizeAndType, sizeof sizeAndType);
	memcpy(((uint8_t*)rawData) + sizeof sizeAndType, fileName.c_str(), (fileName.size() + 1) * sizeof fileName[0]);
}
