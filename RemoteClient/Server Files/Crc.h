#ifndef __CRC_H
#define __CRC_H

#include <stdint.h>

typedef uint32_t CrcCode;

//函数和相关定义在Server中不使用
enum CrcType
{
	CRC8 = 1,
	CRC32 = 2,
};

bool GenCrcCode(void* pData, size_t bytelen, CrcType type, CrcCode* result);

#endif