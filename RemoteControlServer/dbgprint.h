#ifndef _DBG_PRINT_H
#define _DBG_PRINT_H

#include <stdio.h>

//调试模式的一些输出
#ifdef _DEBUG
#define WPREFIX(str) L##str
#define WSTR(str) WPREFIX(str)
#define dbgprintf(...) { fprintf(stderr, "%s,%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); }
#define dbgwprintf(...) { fwprintf(stderr, L"%s,%d: ", WSTR(__FILE__), __LINE__); fwprintf(stderr, __VA_ARGS__); }
#else
#define dbgprintf(...)
#define dbgwprintf(...)
#endif // !_DEBUG

#endif // !_DBG_PRINT_H

