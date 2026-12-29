#ifndef _WIN_INFO_H
#define _WIN_INFO_H

#include <Windows.h>
#include "Protocols.h"

void GetWinKernelInfo(uint32_t* major, uint32_t* minor, flags_t* arch);

#endif // !_WIN_INFO_H

