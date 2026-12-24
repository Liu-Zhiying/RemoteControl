#include "Protocols.h"
#include "Utils.h"
#include <cryptopp/crc.h>

typeid_t Message::getTypeId()
{
	if (rawMsg.size() >= (msgHeaderLen + msgTailLen))
		return *((typeid_t*)rawMsg.data());
	else
		return MessageTypeIds::MT_ReservedType;
}

bool Message::getCrc32Code(crc32_t& crcCode)
{
	if (rawMsg.size() < (msgHeaderLen + msgTailLen))
		return false;
	crcCode = *((crc32_t*)(rawMsg.data() + rawMsg.size() - msgTailLen));
	return true;
}

bool Message::setTypeId(typeid_t id)
{
	if (rawMsg.size() < (msgHeaderLen + msgTailLen))
		return false;
	*((typeid_t*)rawMsg.data()) = id;
	return true;
}

bytelen_t Message::getContentByteLen()
{
	if (rawMsg.size() < (msgHeaderLen + msgTailLen))
		return 0;
	else
		return rawMsg.size() - (msgHeaderLen + msgTailLen);
}
uint8_t* Message::getContentPtr()
{
	if (rawMsg.size() < (msgHeaderLen + msgTailLen))
		return NULL;
	else
		return rawMsg.data() + msgHeaderLen;
}

void Message::setContentByteLen(bytelen_t rawMsgLen)
{
	rawMsg.resize(msgHeaderLen + rawMsgLen + msgTailLen);
	*((bytelen_t*)(rawMsg.data() + sizeof(typeid_t))) = rawMsgLen;
}

bool Message::setCrc32()
{
	if (rawMsg.size() < (msgHeaderLen + msgTailLen))
		return false;
	CryptoPP::CRC32 crc;
	crc.Update(rawMsg.data(), rawMsg.size() - msgTailLen);
	crc.Final(rawMsg.data() + rawMsg.size() - msgTailLen);
	return true;
}

void Message::setTypeIdAndEmptyContent(typeid_t typeId)
{
	setContentByteLen(0);
	setTypeId(typeId);
	setCrc32();
}

Message::MessageStatus Message::checkRawMessage(void* pMsg, bytelen_t msgByteLen)
{
	if (pMsg == NULL || msgByteLen < msgHeaderLen)
		return MessageStatus::MS_MessageImcomplete;
	bytelen_t contentLen = *((bytelen_t*)((typeid_t*)pMsg + 1));
	if (contentLen != msgByteLen - msgHeaderLen - msgTailLen)
		return MessageStatus::MS_MessageImcomplete;
	uint32_t crcCode = *((crc32_t*)((uint8_t*)pMsg + msgByteLen - msgTailLen));

	CryptoPP::CRC32 crc;
	crc32_t crcCodeCal = 0;

	crc.Update((const CryptoPP::byte*)pMsg, msgByteLen - msgTailLen);
	crc.Final((CryptoPP::byte*)&crcCodeCal);
	return !(crcCode ^= crcCodeCal) ? MessageStatus::MS_MessageOk : MessageStatus::MS_MessageCrcError;
}

Message::MessageStatus Message::isValidMessage()
{
	return checkRawMessage(rawMsg.data(), rawMsg.size());
}

bytelen_t Message::getContentByteLenInRawMsg()
{
	return rawMsg.size() >= msgHeaderLen + msgTailLen
		? *((bytelen_t*)(rawMsg.data() + sizeof (typeid_t))) : 0;
}

void MessageWriteHelper::initMessage(Message& msg)
{
	flags = ReadWriteFlags::RWF_Write;
	reason = ReadWriteFailedReason::RWFR_NoError;
	curPos = 0;
	message = &msg;
}

ReadWriteOperation MessageWriteHelper::getNextWriteOperation()
{
	ReadWriteOperation info = {};

	if (curPos < Message::msgHeaderLen)
		info.dataByteLen = Message::msgHeaderLen - curPos;
	else if (curPos < message->getRawMessageByteLen() - Message::msgTailLen)
		info.dataByteLen = message->getRawMessageByteLen() - Message::msgTailLen - curPos;
	else
		info.dataByteLen = message->getRawMessageByteLen() - curPos;

	info.dataStart = message->getRawMessagePtr() + curPos;
	info.flags = flags;

	return info;
}

bool MessageWriteHelper::writeOperationFeedback(bytelen_t writtenByteLen, bool failed)
{
	curPos += writtenByteLen;

	if (failed)
	{
		flags |= ReadWriteFlags::RWF_Failed;
		reason = ReadWriteFailedReason::RWFR_Imcomplete;
	}
	else
	{
		flags |= (curPos == message->getRawMessageByteLen()) ? ReadWriteFlags::RWF_Finished : 0;
	}
	return flags & ReadWriteFlags::RWF_Finished || flags & ReadWriteFlags::RWF_Failed;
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
	reason = ReadWriteFailedReason::RWFR_NoError;
	message = &msg;
}

ReadWriteOperation MessageReadHelper::getNextReadOperation()
{
	ReadWriteOperation info = {};

	if (!message->getRawMessageByteLen())
		message->setContentByteLen(0);
	else if (message->getRawMessageByteLen() == Message::msgHeaderLen + Message::msgTailLen
		&& curPos == Message::msgHeaderLen)
		message->setContentByteLen(message->getContentByteLenInRawMsg());

	if (curPos < Message::msgHeaderLen)
		info.dataByteLen = Message::msgHeaderLen - curPos;
	else if (curPos - Message::msgHeaderLen < message->getContentByteLenInRawMsg())
		info.dataByteLen = message->getContentByteLenInRawMsg() - (curPos - Message::msgHeaderLen);
	else
		info.dataByteLen = message->getRawMessageByteLen() - curPos;

	info.dataStart = message->getRawMessagePtr() + curPos;
	info.flags = flags;

	return info;
}

bool MessageReadHelper::readOperationFeedback(bytelen_t readLen, bool failed)
{
	curPos += readLen;

	if (failed)
	{
		flags |= ReadWriteFlags::RWF_Failed;
		reason = ReadWriteFailedReason::RWFR_Imcomplete;
	}
	else
	{
		flags |= (curPos == (message->getContentByteLenInRawMsg() + Message::msgHeaderLen + Message::msgTailLen)) 
			? ReadWriteFlags::RWF_Finished : 0;
		if (flags & ReadWriteFlags::RWF_Finished && message->isValidMessage() != Message::MessageStatus::MS_MessageOk)
		{
			flags &= ~(ReadWriteFlags::RWF_Finished);
			flags |= ReadWriteFlags::RWF_Failed;
			reason = ReadWriteFailedReason::RWFR_CrcError;
		}
	}

	return flags & ReadWriteFlags::RWF_Finished || flags & ReadWriteFlags::RWF_Failed;
}

bytelen_t FileOperationRequest::getRawDataByteLen() const
{
	return StlContentLen(src) + StlContentLen(dest) + sizeof(Verb);
}

bool FileOperationRequest::parseFromRawData(void* rawData, bytelen_t byteLen)
{
	typedef std::wstring::value_type char_t;
	size_t(*mystrlen)(const char_t*) = wcslen;
	const size_t charLen = sizeof(char_t);
	uint8_t* pByte = (uint8_t*)rawData;

	if (rawData == NULL 
		|| byteLen < sizeof(Verb) + 2 * charLen
		|| *((char_t*)(pByte + byteLen - charLen)))
		return false;

	size_t srcLen = mystrlen((const char_t*)(pByte + sizeof verb));
	if (sizeof(Verb) + (srcLen + 1) * charLen == byteLen)
		return false;

	memcpy(&verb, pByte, sizeof verb);
	pByte += sizeof verb;

	src = (const char_t*)pByte;
	pByte += (srcLen + 1) * charLen;
	dest = (const char_t*)pByte;

	return true;
}

void FileOperationRequest::parseToRawData(void* rawData, bytelen_t byteLen) const
{
	if (rawData == NULL || byteLen < getRawDataByteLen())
		return;

	const uint8_t* dataPtrs[] =
	{
		(uint8_t*)&verb,
		(uint8_t*)src.c_str(),
		(uint8_t*)dest.c_str(),
	};

	const size_t dataLens[] =
	{
		sizeof verb,
		StlContentLen(src),
		StlContentLen(dest),
	};

	const size_t dataCount = sizeof dataPtrs / sizeof dataPtrs[0];

	FillData((uint8_t*)rawData, dataPtrs, dataLens, dataCount);
}

bytelen_t FileListResult::getRawDataByteLen() const
{
	size_t result = sizeof(bytelen_t);
	for (const FileInfo& info : infos)
	{
		result += sizeof info - sizeof info.cFileName;
		result += (std::wcslen(info.cFileName) + 1) * sizeof info.cFileName[0];
	}
	return result;
}

bool FileListResult::parseFromRawData(void* rawData, bytelen_t byteLen)
{
	typedef std::wstring::value_type char_t;

	if (rawData == NULL || byteLen < byteLen)
		return false;

	infos.clear();

	const size_t directCopyByteLen = sizeof *infos.cbegin() - sizeof infos.cbegin()->cFileName;
	bytelen_t* itemCount = (bytelen_t*)rawData;

	bytelen_t processCount = 0;
	FileInfo* pInfo = (FileInfo*)((uint8_t*)rawData + sizeof(bytelen_t));
	FileInfo info = {};

	for (; processCount < *itemCount 
		&& (uint8_t*)pInfo < ((uint8_t*)rawData + byteLen); processCount++)
	{
		memcpy(&info, pInfo, directCopyByteLen);

		const char_t* pwszFileName = (const char_t*)((uint8_t*)pInfo + directCopyByteLen);
		size_t strCharCount = std::wcslen(pwszFileName);
		memcpy(info.cFileName, pwszFileName, (strCharCount + 1) * sizeof info.cFileName[0]);
		pwszFileName += strCharCount + 1;

		infos.push_back(info);

		pInfo = (FileInfo*)pwszFileName;
	}
	if (processCount == *itemCount)
		return true;
	infos.clear();
	return false;
}

void FileListResult::parseToRawData(void* rawData, bytelen_t byteLen) const
{
	if (rawData == NULL || byteLen < getRawDataByteLen())
		return;

	const size_t directCopyByteLen = sizeof * infos.cbegin() - sizeof infos.cbegin()->cFileName;
	bytelen_t itemCount = infos.size();
	uint8_t* pRawData = (uint8_t*)rawData;

	{
		const uint8_t* dataPtr = (const uint8_t*)&itemCount;
		const size_t dataLen = sizeof itemCount;
		pRawData = FillData(pRawData, &dataPtr, &dataLen, 1);
	}

	for (const FileInfo& info : infos)
	{
		const uint8_t* dataPtrs[] = 
		{
			(uint8_t*)&info,
			(uint8_t*)info.cFileName
		};
		const size_t dataLens[] =
		{
			directCopyByteLen,
			(wcslen(info.cFileName) + 1) * sizeof info.cFileName[0],
		};

		const size_t dataCount = sizeof dataPtrs / sizeof dataPtrs[0];

		pRawData = FillData(pRawData, dataPtrs, dataLens, dataCount);
	}
}

bytelen_t FileTransData::getRawDataByteLen() const
{
	return sizeof flags + sizeof startIndex + sizeof fileLen + StlContentLen(filePath) + StlContentLen(data);
}

bool FileTransData::parseFromRawData(void* rawData, bytelen_t byteLen)
{
	if (rawData == NULL || byteLen < sizeof flags + sizeof startIndex)
		return false;

	flags = *((flags_t*)rawData);
	startIndex = *(filelen_t*)((uint8_t*)rawData + sizeof flags);
	fileLen = *(filelen_t*)((uint8_t*)rawData + sizeof flags + sizeof fileLen);
	
	wchar_t* pSearchBegin = (wchar_t*)((uint8_t*)rawData + sizeof flags + sizeof startIndex + sizeof fileLen);
	wchar_t* pSearchEnd = pSearchBegin + (byteLen - sizeof flags - sizeof startIndex + sizeof fileLen) / 2 + 1;

	wchar_t* pNullTerminator = std::find(pSearchBegin, pSearchEnd, 0);

	if (pNullTerminator == (wchar_t*)pSearchEnd)
		return false;

	filePath = (wchar_t*)((uint8_t*)rawData + sizeof flags + sizeof startIndex + sizeof fileLen);
	size_t contentLen = byteLen - sizeof flags - sizeof startIndex - sizeof fileLen - StlContentLen(filePath);

	data.resize(contentLen);	
	memcpy(data.data(), (uint8_t*)rawData + sizeof flags + sizeof startIndex + sizeof fileLen + StlContentLen(filePath), contentLen);

	return true;
}

void FileTransData::parseToRawData(void* rawData, bytelen_t byteLen) const
{
	if (rawData == NULL || byteLen < getRawDataByteLen())
		return;

	bytelen_t dataByteLen = data.size();

	const uint8_t* dataPtrs[] =
	{
		(uint8_t*)&flags,
		(uint8_t*)&startIndex,
		(uint8_t*)&fileLen,
		(uint8_t*)filePath.c_str(),
		data.data(),
	};
	
	const size_t dataLens[] =
	{
		sizeof flags,
		sizeof startIndex,
		sizeof fileLen,
		StlContentLen(filePath),
		data.size(),
	};

	const size_t dataCount = sizeof dataPtrs / sizeof dataPtrs[0];

	FillData((uint8_t*)rawData, dataPtrs, dataLens, dataCount);
}

bytelen_t FileOperationResponse::getRawDataByteLen() const
{
	return sizeof basicInfo + StlContentLen(sourceFileName) + StlContentLen(destnationFileName);
}


bool FileOperationResponse::parseFromRawData(void* rawData, bytelen_t byteLen)
{
	if (rawData == NULL || byteLen <= sizeof basicInfo)
		return false;

	wchar_t* pFileNameEnd = (wchar_t*)((uint8_t*)rawData + byteLen - sizeof *pFileNameEnd);

	if (*pFileNameEnd)
		return false;

	memcpy(&basicInfo, rawData, sizeof basicInfo);
	sourceFileName = (wchar_t*)((uint8_t*)rawData + sizeof basicInfo);

	if (sizeof basicInfo + StlContentLen(sourceFileName) == byteLen)
		return false;

	destnationFileName = (wchar_t*)((uint8_t*)rawData + sizeof basicInfo + StlContentLen(sourceFileName));

	return true;
}

void FileOperationResponse::parseToRawData(void* rawData, bytelen_t byteLen) const
{
	if (rawData == NULL || byteLen < getRawDataByteLen())
		return;

	const uint8_t* dataPtrs[] =
	{
		(uint8_t*)&basicInfo,
		(uint8_t*)sourceFileName.c_str(),
		(uint8_t*)destnationFileName.c_str()
	};
	
	const size_t dataLens[] =
	{
		sizeof basicInfo,
		StlContentLen(sourceFileName),
		StlContentLen(destnationFileName),
	};

	const size_t dataCount = sizeof dataPtrs / sizeof dataPtrs[0];

	FillData((uint8_t*)rawData, dataPtrs, dataLens, dataCount);
}
