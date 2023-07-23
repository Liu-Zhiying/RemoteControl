#ifndef _STRING_EXT_H
#define _STRING_EXT_H

#include <string>
#include <Windows.h>

#if defined(UNICODE) || defined(_UNICODE)
typedef std::wstring tstring;
#else
typedef std::string tstring;
#endif

void WStrToStr(LPCWSTR pWStr, std::wstring& out);

#endif // !_STRING_EXT_H

