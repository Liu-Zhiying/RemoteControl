#include "Crc.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <Windows.h>

struct CrcAlgorithmInfo
{
	//Not Used
	const char* name;
	uint64_t crcg;
	size_t crcBitLen;
	CrcCode initXorVal;
	CrcCode resultXorVal;
	bool isRefVal;
};

static CrcAlgorithmInfo infos[] = {
	// CRC算法名，CRC生成数（省去高位的1），初始值，结果异或值，反转bit
	{ "CRC8", 0x7, 8, 0, 0, false },
	{ "CRC32" ,0x4C11DB7, 32, 0xffffffff, 0xffffffff, true },
};

#define ALG_INFO_SIZE (sizeof infos / sizeof infos[0])
#define GET_BIT(p, i) ((*(((uint8_t*)(p)) + ((i) / 8)) & (1 << (7 - ((i) % 8)))) ? 1 : 0)

//数据位反转函数
void ReverseDataBits(void* pData, size_t byteLen)
{
	uint8_t* pByte = (uint8_t*)pData;
	for (size_t index = 0; index < byteLen; index++)
	{
		uint8_t temp = 0;
		for (size_t bitOffset = 0; bitOffset < 8; bitOffset++)
		{
			if (*(pByte + index) & (0x1 << bitOffset))
				temp |= (0x1 << (7 - bitOffset));
		}
		*(pByte + index) = temp;
	}
}

//CRC 核心算法
CrcCode GenCrcCodeImpl(void* pData, size_t byteLen, uint64_t crcg, size_t crcBitLen, uint64_t initVal)
{
	uint8_t* pByte = (uint8_t*)pData;
	uint64_t result = initVal;
	size_t dataBitLen = byteLen * 8;
	size_t calBitLen = dataBitLen + crcBitLen;
	size_t currentBitIndex = 0;
	uint64_t data = 0;
	uint64_t andVal = 0;

	for (size_t index = 0; index < crcBitLen; index++)
		andVal |= (((uint64_t)1) << index);

	for (size_t index = 0; index < crcBitLen; index++)
	{
		data <<= 1;
		if (currentBitIndex < dataBitLen)
			data |= GET_BIT(pData, currentBitIndex);
		++currentBitIndex;
	}

	result ^= data;

	while (currentBitIndex < calBitLen)
	{
		if (result & ((((uint64_t)1) << (crcBitLen - 1))))
			result = (result << 1) ^ crcg;
		else
			result <<= 1;

		if (currentBitIndex < dataBitLen)
			result |= GET_BIT(pData, currentBitIndex);

		++currentBitIndex;
	}

	return (CrcCode)result & andVal;
}

//获取 CRC （预处理实现，核心算法调用GenCrcCodeImpl）
bool GenCrcCode(void* pData, size_t byteLen, CrcType type, CrcCode* result)
{

	ULONGLONG start = GetTickCount64();

	if (!type || type > ALG_INFO_SIZE || pData == NULL || !byteLen || result == NULL)
		return false;
	CrcAlgorithmInfo* pInfo = &infos[type - 1];
	uint8_t* pDataCopy = (uint8_t*)pData;

	//反转字节
	if (pInfo->isRefVal)
	{
		pDataCopy = new uint8_t[byteLen];
		if (pDataCopy == NULL)
			return false;
		memcpy(pDataCopy, pData, byteLen);
		ReverseDataBits(pDataCopy, byteLen);
	}

	//计算CRC
	*result = GenCrcCodeImpl(pDataCopy, byteLen, pInfo->crcg, pInfo->crcBitLen, pInfo->initXorVal);

	//释放资源 反转结果 XOR结果
	if (pInfo->isRefVal)
	{
		delete[] pDataCopy;
		CrcCode temp = 0;
		for (size_t bitOffset = 0; bitOffset < (sizeof temp * 8); bitOffset++)
		{
			if (*result & (1 << bitOffset))
				temp |= (1 << ((sizeof temp * 8) - 1 - bitOffset));
		}
		*result = temp;
		*result ^= pInfo->resultXorVal;
	}

	ULONGLONG end = GetTickCount64() - start;

	printf("Image restore time used %lld\n", end);

	return true;
}