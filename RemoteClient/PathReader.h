#ifndef _PATH_READER_H
#define _PATH_READER_H

#include <stdint.h>

//简单的分隔路径的类
template<typename CharType, CharType separatorChar, CharType endChar = 0>
class PathReaderBase
{
	size_t curBegCharIndex;
	size_t curEndCharIndex;
	CharType* pStr;
	PathReaderBase(const CharType* pStr) noexcept : pStr(pStr), curBegCharIndex(0), curEndCharIndex(0) {}
	PathReaderBase(const PathReaderBase& obj) = default;
	PathReaderBase& operator = (const PathReaderBase& obj) = default;
	bool GetNextDirectoryName(size_t& begin, size_t& end)
	{
		//遇到结尾停下来
		while (pStr[curEndCharIndex] != endChar)
		{
			//更新开始索引
			if (pStr[curEndCharIndex] == separatorChar)
			{
				curBegCharIndex = !curEndCharIndex ? 0 : curEndCharIndex + 1;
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

//char 和 wchar_t 版本 的 PathReader
using PathReaderA = PathReaderBase<char, '\\'>;
using PathReaderW = PathReaderBase<wchar_t, L'\\'>;

//和 Windows SDK 一样 自动 选择
#if defined(UNICODE) || defined(_UNICODE)
using PathReader = PathReaderW;
#else
using PathReader = PathReaderA;
#endif

#endif