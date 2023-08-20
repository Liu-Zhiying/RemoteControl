#include "Protocols.h"
#include <cstring>
#include <cryptopp/crc.h>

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
	if (content == NULL && byteLen)
	{
		rawMsg.clear();
	}
	else
	{
		setContentByteLen(byteLen);
		memcpy(&rawMsg[0], &typeId, sizeof typeId);
		memcpy(&rawMsg[0] + sizeof typeId + sizeof byteLen, content, byteLen);

		CryptoPP::CRC32 crc;

		crc.Update(&rawMsg[0], sizeof(typeid_t) + sizeof(bytelen_t) + byteLen);
		crc.Final((&rawMsg[0] + sizeof typeId + sizeof byteLen + byteLen));
	}
	return *this;
}

Message& Message::setContentAndTypeId(typeid_t typeId, ContentConvertable& content)
{
	bytelen_t byteLen = content.getRawDataByteLen();
	setContentByteLen(byteLen);
	memcpy(&rawMsg[0], &typeId, sizeof typeId);
	content.parseToRawData(&rawMsg[0] + sizeof typeId + sizeof byteLen, byteLen);
	
	CryptoPP::CRC32 crc;
	
	crc.Update(&rawMsg[0], sizeof(typeid_t) + sizeof(bytelen_t) + byteLen);
	crc.Final((&rawMsg[0] + sizeof typeId + sizeof byteLen + byteLen));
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
	uint32_t crcCode = *((CrcCode*)(((uint8_t*)pMsg) + msgByteLen - sizeof(CrcCode)));

	CryptoPP::CRC32 crc;
	uint32_t crcCodeCal = 0;

	crc.Update((const CryptoPP::byte*)pMsg, msgByteLen - sizeof(CrcCode));
	crc.Final((CryptoPP::byte*)&crcCodeCal);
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

void Message::setTypeId(typeid_t id)
{
	if (rawMsg.size() >= sizeof(typeid_t))
		*((typeid_t*)&rawMsg[0]) = id;
}

void Message::setContentByteLen(bytelen_t byteLen)
{
	rawMsg.resize(sizeof(typeid_t) + sizeof(bytelen_t) + byteLen + sizeof(CrcCode));
	*(bytelen_t*)(&rawMsg[0] + sizeof(typeid_t)) = byteLen;
}

void MessageWriteHelper::initMessage(Message& msg)
{
	flags = ReadWriteFlags::Write;
	reason = ReadWriteFailedReason::NoError;
	curPos = 0;
	message = &msg;
}

ReadWriteOperation MessageWriteHelper::getNextWriteOperation()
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

bool MessageWriteHelper::writeOperationFeedback(bytelen_t writtenByteLen, bool failed)
{
	curPos += writtenByteLen;

	if (failed)
	{
		flags |= ReadWriteFlags::Failed;
		reason = ReadWriteFailedReason::Imcomplete;
	}
	else
	{
		flags |= (curPos == message->getRawMessageByteLen()) ? ReadWriteFlags::Finished : 0;
	}
	return flags & ReadWriteFlags::Finished || flags & ReadWriteFlags::Failed;
}

Message* MessageWriteHelper::getMessage()
{
	return message;
}

flags_t MessageWriteHelper::getFlags()
{
	return flags;
}

flags_t MessageWriteHelper::getFailedReason()
{
	return reason;
}

void MessageReadHelper::initMessage(Message& msg)
{
	flags = 0;
	msg.rawMsg.clear();
	curPos = 0;
	reason = ReadWriteFailedReason::NoError;
	message = &msg;
}

ReadWriteOperation MessageReadHelper::getNextReadOperation()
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

bool MessageReadHelper::readOperationFeedback(bytelen_t readLen, bool failed)
{
	curPos += readLen;

	if (failed)
	{
		flags |= ReadWriteFlags::Failed;
		reason = ReadWriteFailedReason::Imcomplete;
	}
	else
	{
		flags |= (curPos == (message->getContentByteLenInRawMsg() + sizeof(bytelen_t) + sizeof(typeid_t) + sizeof(CrcCode))) ? ReadWriteFlags::Finished : 0;
		if (flags & ReadWriteFlags::Finished && message->isValidMessage() != Message::MessageStatus::MessageOk)
		{
			flags &= ~(ReadWriteFlags::Finished);
			flags |= ReadWriteFlags::Failed;
			reason = ReadWriteFailedReason::CrcError;
		}
	}
	return flags & ReadWriteFlags::Finished || flags & ReadWriteFlags::Failed;
}

Message* MessageReadHelper::getMessage()
{
	return message;
}

flags_t MessageReadHelper::getFlags()
{
	return flags;
}

flags_t MessageReadHelper::getFailedReason()
{
	return reason;
}

bytelen_t FileOperationRequest::getRawDataByteLen()
{
	return (src.size() + 1) * sizeof src[0] + (dest.size() + 1) * sizeof dest[0]
		+ sizeof(Verb);
}

bool FileOperationRequest::parseFromRawData(void* rawData, bytelen_t byteLen)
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

void FileOperationRequest::parseToRawData(void* rawData, bytelen_t byteLen)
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
		result += sizeof info - sizeof info.cFileName;
		result += (std::wcslen(info.cFileName) + 1) * sizeof(info.cFileName[0]);
	}
	return result;
}

bool FileListResult::parseFromRawData(void* rawData, bytelen_t byteLen)
{
	if (rawData == NULL || !byteLen)
		return false;

	infos.clear();

	const size_t directCopyByteLen = sizeof *infos.cbegin() - sizeof infos.cbegin()->cFileName;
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

		pInfo = (FileInfo*)pwszFileName;

		infos.push_back(info);
	}
	return true;
}

void FileListResult::parseToRawData(void* rawData, bytelen_t byteLen)
{
	if (rawData == NULL || byteLen < getRawDataByteLen())
		return;

	const size_t directCopyByteLen = sizeof * infos.cbegin() - sizeof infos.cbegin()->cFileName;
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
	}

}

bytelen_t FileTransData::getRawDataByteLen()
{
	return sizeof(bytelen_t) * 2 + data.size() * data[0];
}

bool FileTransData::parseFromRawData(void* rawData, bytelen_t byteLen)
{
	if (rawData == NULL || byteLen < sizeof startIndex + sizeof(bytelen_t))
		return false;

	bytelen_t dataByteLen = *((bytelen_t*)(((filelen_t*)byteLen) + 1));
	if (dataByteLen > byteLen - sizeof(filelen_t) + sizeof(bytelen_t))
		return false;

	startIndex = *(filelen_t*)byteLen;

	uint8_t* pData = (uint8_t*)rawData + byteLen - dataByteLen;
	bytelen_t index = 0;
	for (index = 0; index < dataByteLen; index++)
		data.push_back(pData[index]);

	return true;
}

void FileTransData::parseToRawData(void* rawData, bytelen_t byteLen)
{
	if (rawData == NULL || byteLen < getRawDataByteLen())
		return;

	memcpy(rawData, &startIndex, sizeof startIndex);
	bytelen_t dataByteLen = data.size();
	memcpy(((bytelen_t*)rawData) + 1, &dataByteLen, sizeof dataByteLen);

	uint8_t* pDest = (uint8_t*)rawData + sizeof(bytelen_t) * 2;
	memcpy(pDest, &data[0], data.size());
}

bytelen_t FileOperationResponse::getRawDataByteLen()
{
	return sizeof basicInfo + (fileName.size() + 1) * sizeof fileName[0];
}

bool FileOperationResponse::parseFromRawData(void* rawData, bytelen_t byteLen)
{
	if (rawData == NULL || byteLen <= sizeof basicInfo)
		return false;

	wchar_t* pFileNameEnd = ((wchar_t*)(((uint8_t*)rawData) + byteLen)) - 1;

	if (*pFileNameEnd)
		return false;

	basicInfo = *((BasicInfoType*)rawData);
	fileName = ((wchar_t*)(((uint8_t*)rawData) + sizeof basicInfo));

	return true;
}

void FileOperationResponse::parseToRawData(void* rawData, bytelen_t byteLen)
{
	if (rawData == NULL || byteLen < getRawDataByteLen())
		return;
	memcpy(rawData, &basicInfo, sizeof basicInfo);
	memcpy(((uint8_t*)rawData) + sizeof basicInfo, fileName.c_str(), (fileName.size() + 1) * sizeof fileName[0]);
}

bool ScreenImageTransHelper::fillMessageWithImage(Message & msg, ScreenCapture & capturer)
{
	bytelen_t byteLen;
	D3DSURFACE_DESC dest;
	uint32_t cursorX = 0, cursorY = 0;
	uint8_t* pResult = NULL;
	bool result = capturer.capture(&dest, &byteLen, &pResult, &cursorX, &cursorY, &ScreenImageTransHelper::messageAllocCallback, &msg);
	if (result)
	{
		byteLen += 4 * sizeof(uint32_t);
		uint32_t* pFront = (uint32_t*)msg.getContentPtr();
		pFront[0] = dest.Width;
		pFront[1] = dest.Height;
		pFront[2] = cursorX;
		pFront[3] = cursorY;
		*((flags_t*)msg.getRawMessagePtr()) = Message::MessageTypeIds::ImageType;

		CryptoPP::CRC32 crc;

		crc.Update(&msg.rawMsg[0], sizeof(typeid_t) + sizeof(bytelen_t) + byteLen);
		crc.Final((&msg.rawMsg[0] + sizeof(typeid_t) + sizeof byteLen + byteLen));
	}
	else
	{
		msg.setContentByteLen(0);
	}
	return result;
}

bool ScreenImageTransHelper::getFrontInfoInMessage(Message& msg, int32_t* pWidth, int32_t* pHeight,
	int32_t* pX, int32_t* pY)
{
	if (msg.getTypeId() == Message::MessageTypeIds::ImageType
		&& msg.getContentByteLen() > 4 * sizeof(uint32_t))
	{
		uint32_t* pFront = (uint32_t*)msg.getContentPtr();
		if (pWidth != NULL)
			*pWidth = pFront[0];
		if (pHeight != NULL)
			*pHeight = pFront[1];
		if (pX != NULL)
			*pX = pFront[2];
		if (pY != NULL)
			*pY = pFront[3];
		return true;
	}
	return false;
}

void* ScreenImageTransHelper::getImageRawDataInMessage(Message& msg, bytelen_t* pByteLen)
{
	if (msg.getTypeId() == Message::MessageTypeIds::ImageType
		&& msg.getContentByteLen() > 4 * sizeof(uint32_t))
	{
		if (pByteLen != NULL)
			*pByteLen = msg.getContentByteLen() - 4 * sizeof(uint32_t);
		return (uint8_t*)msg.getContentPtr() + 4 * sizeof(uint32_t);
	}
	return NULL;
}

uint8_t* ScreenImageTransHelper::messageAllocCallback(bytelen_t byteLen, void* param)
{
	Message* pMsg = (Message*)param;
	pMsg->setContentByteLen(byteLen + 4 * sizeof(uint32_t));
	return (uint8_t*)pMsg->getContentPtr() + 4 * sizeof(uint32_t);
}


void ReadAMessage(Message& msg, MessageReadHelper& recver, SOCKET clientSock)
{
	int recvLen = 0;
	recver.initMessage(msg);
	do
	{
		ReadWriteOperation operation = recver.getNextReadOperation();
		recvLen = recv(clientSock, (char*)operation.dataStart, (int)operation.dataByteLen, 0);
	} while (!recver.readOperationFeedback(recvLen, recvLen <= 0 && WSAGetLastError() != EINTR));
}

void WriteAMessage(Message& msg, MessageWriteHelper& sender, SOCKET clientSock)
{
	int sendLen = 0;
	sender.initMessage(msg);
	do
	{
		ReadWriteOperation operation = sender.getNextWriteOperation();
		sendLen = send(clientSock, (char*)operation.dataStart, (int)operation.dataByteLen, 0);
	} while (!sender.writeOperationFeedback(sendLen, sendLen < 0 && WSAGetLastError() != EINTR));
}

