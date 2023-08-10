#ifndef _CLIENT_EXT_H
#define _CLIENT_EXT_H

//一些客户端单独的工具代码

#include <afx.h>
#include "Server Files/DateTime.h"
#include <string>

//简单的分隔路径的类
template<typename CharType, CharType separatorChar, CharType endChar = 0>
class PathReaderBase
{
	size_t curBegCharIndex;
	size_t curEndCharIndex;
	const CharType* pStr;
	bool changeCurBegIndex;
public:
	PathReaderBase(const CharType* pStr) noexcept : pStr(pStr), curBegCharIndex(0), curEndCharIndex(0), changeCurBegIndex(false) {}
	PathReaderBase(const PathReaderBase<CharType, separatorChar, endChar>& obj) = default;
	PathReaderBase& operator = (const PathReaderBase<CharType, separatorChar, endChar>& obj) = default;
	bool GetNextDirectoryName(size_t& begin, size_t& end)
	{
		//遇到结尾停下来
		while (pStr[curEndCharIndex] != endChar)
		{
			//更新开始索引
			if (pStr[curEndCharIndex] == separatorChar)
			{
				if (changeCurBegIndex)
					curBegCharIndex = curEndCharIndex - 1;
				else
					changeCurBegIndex = true;
				break;
			}
			//递增结尾
			++curEndCharIndex;
		}
		//写入回参
		begin = curBegCharIndex;
		end = curEndCharIndex;
		//对字符串结尾进行判断，确认是否是是最后一个名字
		return pStr[curEndCharIndex] == endChar;
	}
};

template<typename CharType, CharType separatorChar, CharType endChar = 0>
class RPathReaderBase
{
	size_t curBegCharIndex;
	size_t curEndCharIndex;
	const CharType* pStr;
	bool changeCurEndIndex;
public:
	RPathReaderBase(const CharType* pStr) noexcept : pStr(pStr), changeCurEndIndex(false)
	{
		auto charLen = [](const CharType* pStr) -> size_t {
			const CharType* pBeg = pStr;
			while (*(pStr) != endChar) ++pStr;
			return pStr - pBeg;
		};
		size_t strLen = charLen(pStr);
		curBegCharIndex = strLen;
		curEndCharIndex = strLen;
	}
	RPathReaderBase(const RPathReaderBase<CharType, separatorChar, endChar>& obj) = default;
	RPathReaderBase& operator = (const RPathReaderBase<CharType, separatorChar, endChar>& obj) = default;
	bool GetNextDirectoryName(size_t& begin, size_t& end)
	{
		//遇到结尾停下来
		while (curBegCharIndex)
		{
			//更新开始索引
			if (pStr[curBegCharIndex] == separatorChar)
			{
				if (changeCurEndIndex)
					curEndCharIndex = curBegCharIndex + 1;
				else
					changeCurEndIndex = true;
				break;
			}
			//递增结尾
			--curBegCharIndex;
		}
		//写入回参
		begin = curBegCharIndex;
		end = curEndCharIndex;
		//对字符串结尾进行判断，确认是否是是最后一个名字
		return !curBegCharIndex;
	}
};

//char 和 wchar_t 版本 的 PathReader
using PathReaderA = PathReaderBase<char, '\\'>;
using PathReaderW = PathReaderBase<wchar_t, L'\\'>;

using RPathReaderA = RPathReaderBase<char, '\\'>;
using RPathReaderW = RPathReaderBase<wchar_t, L'\\'>;

//和 Windows SDK 一样 自动 选择
#if defined(UNICODE) || defined(_UNICODE)
using PathReader = PathReaderW;
using RPathReader = RPathReaderW;
#else
using PathReader = PathReaderA;
using RPathReader = RPathReaderA;
#endif

#if defined(UNICODE) || defined(_UNICODE)
typedef std::wstring tstring;
#else
typedef std::string tstring;
#endif

//把时间日转换为字符串
#define FORMAT_DATETIME_TO_CSTR(dt, out) (out).Format(_T("%d-%d-%d %d:%d:%d"),			\
	(dt).tm_year, (dt).tm_mon, (dt).tm_mday, (dt).tm_hour, (dt).tm_min, (dt).tm_sec)


//记录服务器的连接地址和端口
struct ServerInfo
{
	static DWORD ipAddress;
	static WORD port;
};

#endif // !_CLIENT_EXT_H

