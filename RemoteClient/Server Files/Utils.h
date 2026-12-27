#ifndef _UTILS_H
#define _UTILS_H

#include <stdint.h>
#include <string>
#include <WinSock.h>
#include "Protocols.h"
#include "Config.h"

uint8_t* FillData(uint8_t* fillStart, const uint8_t** pFillData, 
	const size_t* pDataLens, const size_t dataCount);

template<typename Stl>
size_t StlContentLen(const Stl& s)
{
	return s.size() * sizeof *s.cbegin();
}

template<>
size_t StlContentLen<std::string>(const std::string& s);

template<>
size_t StlContentLen<std::wstring>(const std::wstring& s);

//使用MessageReeadHelper写入一条完整Message
bool ReadAMessageRaw(MessageReadHelper& helper, Message& msg, SOCKET clientSock);
//使用MessageWriteHelper写入一条完整Message
bool WriteAMessageRaw(MessageWriteHelper &helper, Message& msg, SOCKET clientSock);


//使用MessageReeadHelper写入一条完整Message，带加密
bool ReadAMessageCrypto(MessageReadHelper& helper, Message& msg, SOCKET clientSock, const std::wstring& key);
//使用MessageWriteHelper写入一条完整Message，带解密
bool WriteAMessageCrypto(MessageWriteHelper& helper, Message& msg, SOCKET clientSock, const std::wstring& key);

//multi byte string to wide string.
std::string WideToMultiByte(const std::wstring& source);
//wdie string to multi byte string.
std::wstring MultiByteToWide(const std::string& source);

#define ReadAMessage(...) ReadAMessageCrypto(__VA_ARGS__, globalConfig.encryptoKey)
#define WriteAMessage(...) WriteAMessageCrypto(__VA_ARGS__, globalConfig.encryptoKey)

#endif // _UTILS_H

