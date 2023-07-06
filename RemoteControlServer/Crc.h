#ifndef __CRC_H
#define __CRC_H

#include <stdint.h>

typedef uint32_t CrcCode;

enum CrcType
{
	CRC8 = 1,
	CRC32 = 2,
};

bool GenCrcCode(void* pData, size_t bytelen, CrcType type, CrcCode* result);

#endif