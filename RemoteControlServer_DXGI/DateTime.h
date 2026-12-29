#ifndef __DATETIME_H
#define __DATETIME_H

//#include <ctime>
//#include <Windows.h>

//从标准库tm结构拷贝，删除了一下成员
//主要是为了防止tm的实现在不同的编译器上有差异
struct DateTime
{
	int tm_sec;   // seconds after the minute - [0, 60] including leap second
	int tm_min;   // minutes after the hour - [0, 59]
	int tm_hour;  // hours since midnight - [0, 23]
	int tm_mday;  // day of the month - [1, 31]
	int tm_mon;   // months since January - [0, 11]
	int tm_year;  // years since 1900
};

#define FROM_TM(tm_s, datetime_s)                                                                   \
{                                                                                                   \
    (datetime_s).tm_sec = (tm_s).tm_sec;                                                            \
    (datetime_s).tm_min = (tm_s).tm_min;                                                            \
    (datetime_s).tm_hour = (tm_s).tm_hour;                                                          \
    (datetime_s).tm_mday = (tm_s).tm_mday;                                                          \
    (datetime_s).tm_mon = (tm_s).tm_mon;                                                            \
    (datetime_s).tm_year = (tm_s).tm_year;                                                          \
}                                                                                                   \


#define FROM_SYSTIME(systime_s, datetime_s)															\
{																									\
	(datetime_s).tm_sec = (systime_s).wSecond;                                                      \
	(datetime_s).tm_min = (systime_s).wMinute;                                                      \
	(datetime_s).tm_hour = (systime_s).wHour;                                                       \
	(datetime_s).tm_mday = (systime_s).wDay;                                                        \
	(datetime_s).tm_mon = (systime_s).wMonth;                                                       \
	(datetime_s).tm_year = (systime_s).wYear;                                                       \
}																									\


#endif // !__DATETIME_H

