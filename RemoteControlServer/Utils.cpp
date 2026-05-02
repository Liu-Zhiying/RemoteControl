#include "Utils.h"
#include <string.h>


//写入一组数据到指定位置
//fillStart 写入开始位置
//pFillData 写入数据的指针的数组
//pDataLens 写入数据的长度
//dataCount 写入数据的数量
//返回 写入的结束地址
uint8_t* FillData(uint8_t* fillStart, const uint8_t** pFillData,
	const size_t* pDataLens, const size_t dataCount)
{
	for (size_t count = 0; count < dataCount; count++)
	{
		memcpy(fillStart, pFillData[count], pDataLens[count]);
		fillStart += pDataLens[count];
	}
	return fillStart;
}
bool ReadAMessage(MessageReadHelper& helper, Message& msg, SOCKET clientSock)
{
	int recvLen = 0;
	helper.initMessage(msg);
	do
	{
		ReadWriteOperation operation = helper.getNextReadOperation();
		recvLen = recv(clientSock, (char*)operation.dataStart, (int)operation.dataByteLen, 0);
	} while (!helper.readOperationFeedback(recvLen, recvLen <= 0 && WSAGetLastError() != EINTR));
	return !(helper.getFlags() & ReadWriteFlags::RWF_Failed);
}
bool WriteAMessage(MessageWriteHelper& helper, Message& msg, SOCKET clientSock)
{
	int sendLen = 0;
	helper.initMessage(msg);
	do
	{
		ReadWriteOperation operation = helper.getNextWriteOperation();
		sendLen = send(clientSock, (char*)operation.dataStart, (int)operation.dataByteLen, 0);
	} while (!helper.writeOperationFeedback(sendLen, sendLen < 0 && WSAGetLastError() != EINTR));
	return !(helper.getFlags() & ReadWriteFlags::RWF_Failed);
	return false;
}
std::string WideToMultiByte(const std::wstring& source)
{
	if (source.empty()) return {};
	int len = WideCharToMultiByte(GetACP(), 0, source.c_str(), -1,
		nullptr, 0, nullptr, nullptr);
	std::vector<char> buf(len);
	WideCharToMultiByte(936, 0, source.c_str(), -1,
		buf.data(), len, nullptr, nullptr);
	return buf.data();
}
std::wstring MultiByteToWide(const std::string& source)
{
	if (source.empty()) return {};
	int len = MultiByteToWideChar(GetACP(), 0, source.c_str(), -1, nullptr, 0);
	std::vector<wchar_t> buf(len);
	MultiByteToWideChar(936, 0, source.c_str(), -1, buf.data(), len);
	return buf.data();
}
template<>
size_t StlContentLen<std::string>(const std::string& s)
{
	return (s.size() + 1) * sizeof * s.cbegin();
}

template<>
size_t StlContentLen<std::wstring>(const std::wstring& s)
{
	return (s.size() + 1) * sizeof * s.cbegin();
}
