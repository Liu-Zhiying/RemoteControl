#include "Protocols.h"
#include "Utils.h"
#include "dbgprint.h"
#include <cryptopp/crc.h>
#include <cryptopp/aes.h>
#include <cryptopp/gcm.h>
#include <cryptopp/filters.h>
#include <cryptopp/osrng.h>
#include <cryptopp/secblock.h>

static CryptoPP::SecByteBlock MakeAesKey(const std::wstring& wstr) {
	static_assert(sizeof(wchar_t) == 2, "Windows wchar_t is 2 bytes");
	constexpr size_t KEY_LEN = 32;

	CryptoPP::SecByteBlock key(KEY_LEN);
	std::memset(key.data(), 0, KEY_LEN); // 必须把所有32字节清零，消除Release未初始化垃圾

	size_t byteLen = (((wstr.size() * sizeof(wchar_t)) < (KEY_LEN)) ? (wstr.size() * sizeof(wchar_t)) : (KEY_LEN));
	if (byteLen > 0) {
		std::memcpy(key.data(), wstr.data(), byteLen);
	}
	return key;
}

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

bool EncryptoedData::encryptoMessage(Message& message, const std::wstring& key)
{
	try {
		// 基本检查：只读 message，不做任何修改
		if (message.rawMsg.size() < Message::msgHeaderLen + Message::msgTailLen)
			return false;
		if (message.getTypeId() == Message::MT_EncryptoedData)
			return false;

		CryptoPP::SecByteBlock aesKey = MakeAesKey(key);

		// 明文 = 原始 rawMsg 的拷贝（只读使用）
		const std::vector<uint8_t> plainRaw = message.rawMsg;

		// 生成 12 字节随机 IV（GCM 推荐 96-bit）
		CryptoPP::AutoSeededRandomPool prng;
		CryptoPP::SecByteBlock iv(12);
		prng.GenerateBlock(iv, iv.size());

		// GCM 加密：AuthenticatedEncryptionFilter 自动在密文末尾附加 16 字节 Tag
		CryptoPP::GCM<CryptoPP::AES>::Encryption enc;
		enc.SetKeyWithIV(aesKey, aesKey.size(), iv, iv.size());

		std::string cipher;
		CryptoPP::StringSource ss(
			plainRaw.data(), plainRaw.size(), true,
			new CryptoPP::AuthenticatedEncryptionFilter(
				enc, new CryptoPP::StringSink(cipher)));

		// ★ rawData = IV + 密文(含 Tag)，不带包头/typeid/CRC
		rawData.clear();
		rawData.reserve(iv.size() + cipher.size());
		rawData.insert(rawData.end(), iv.begin(), iv.end());
		rawData.insert(rawData.end(),
			reinterpret_cast<const uint8_t*>(cipher.data()),
			reinterpret_cast<const uint8_t*>(cipher.data()) + cipher.size());

		return true;
	}
	catch (...) {
		return false;
	}
}
bool EncryptoedData::decryptoMessage(Message& message, const std::wstring& key)
{
	try {
		// 1. rawData 必须至少包含 IV(12) + GCM Tag(16)
		if (rawData.size() < 12 + 16)
			return false;

		CryptoPP::SecByteBlock aesKey = MakeAesKey(key);
		// 2. 拆出 IV 和 密文+Tag
		CryptoPP::SecByteBlock iv(12);
		std::memcpy(iv.data(), rawData.data(), 12);

		const uint8_t* cipherPtr = rawData.data() + 12;
		const size_t   cipherLen = rawData.size() - 12;

		// 3. GCM 解密：AuthenticatedDecryptionFilter 自动校验末尾 16 字节 Tag
		//    校验失败会抛异常，被 catch(...) 捕获后返回 false
		CryptoPP::GCM<CryptoPP::AES>::Decryption dec;
		dec.SetKeyWithIV(aesKey, aesKey.size(), iv.data(), iv.size());

		std::string recovered;
		CryptoPP::StringSource ss(
			cipherPtr, cipherLen, true,
			new CryptoPP::AuthenticatedDecryptionFilter(
				dec, new CryptoPP::StringSink(recovered)));

		// 4. 解密出的明文应是一个完整的原始 Message 包
		//    先放进临时 vector，验证通过后再写回 message，避免污染调用方对象
		std::vector<uint8_t> plainRaw(
			reinterpret_cast<const uint8_t*>(recovered.data()),
			reinterpret_cast<const uint8_t*>(recovered.data()) + recovered.size());

		// 5. 基本长度检查：至少要有包头 + 包尾
		if (plainRaw.size() < Message::msgHeaderLen + Message::msgTailLen)
			return false;

		// 6. 写回 message 并验证原始消息完整性（包头、contentLen、CRC）
		message.rawMsg = std::move(plainRaw);

		if (message.isValidMessage() != Message::MS_MessageOk) {
			message.rawMsg.clear();   // 验证失败则清空，不留半截数据
			return false;
		}

		return true;
	}
	catch (...) {
		// Tag 校验失败 / 密文损坏 / 密钥错误 都走到这里
		message.rawMsg.clear();
		return false;
	}
}

void EncryptoedData::parseToRawData(void* rawData, bytelen_t byteLen) const
{
	if (rawData == NULL || byteLen < getRawDataByteLen())
		return;

	const uint8_t* dataPtrs[] =
	{
		(uint8_t*)this->rawData.data()
	};

	const size_t dataLens[] =
	{
		this->rawData.size()
	};

	const size_t dataCount = sizeof dataPtrs / sizeof dataPtrs[0];

	FillData((uint8_t*)rawData, dataPtrs, dataLens, dataCount);

}

bool EncryptoedData::parseFromRawData(void* rawData, bytelen_t byteLen)
{
	this->rawData.resize(byteLen);
	memcpy((void*)this->rawData.data(), rawData, byteLen);
	return true;
}
