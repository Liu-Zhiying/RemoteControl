#ifndef _UTILS_H
#define _UTILS_H

#include <stdint.h>
#include <string>
#include <WinSock.h>
#include "Protocols.h"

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
bool ReadAMessage(MessageReadHelper& helper, Message& msg, SOCKET clientSock);
//使用MessageWriteHelper写入一条完整Message
bool WriteAMessage(MessageWriteHelper &helper, Message& msg, SOCKET clientSock);
//multi byte string to wide string.
std::string WideToMultiByte(const std::wstring& source);
//wdie string to multi byte string.
std::wstring MultiByteToWide(const std::string& source);


#endif // _UTILS_H

