/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#ifndef PARKING_CLOCK_H
#define PARKING_CLOCK_H

#include "basic_types.h"
#include "membership.h"

#include <string>

namespace parking {

// [lw] 界面显示和本地日期计算所需的拆分时间。
struct LocalDateTime {
    int year;
    int month;
    int day;
    int hour;
    int minute;
    int second;

    LocalDateTime();
    LocalDateTime(int yearValue,
                  int monthValue,
                  int dayValue,
                  int hourValue,
                  int minuteValue,
                  int secondValue);
};

// [lw] 读取电脑当前时间，返回从1970-01-01起的秒数；失败返回-1。
TimeSeconds lwGetSystemTimeSeconds();

// [lw] 把时间戳转换为电脑本地时区的年月日时分秒。
bool lwConvertToLocalDateTime(TimeSeconds timestamp,
                              LocalDateTime* result,
                              std::string* reason);

// [lw] 从时间戳取得会员每日/年度规则所需的本地日期。
bool lwDateFromTimestamp(TimeSeconds timestamp,
                         CalendarDate* result,
                         std::string* reason);

// [lw] 格式化为 YYYY-MM-DD HH:MM。
std::string lwFormatLocalDateTime(const LocalDateTime& value);

// [lw] 格式化为 YYYY-MM-DD HH:MM:SS，供运营台实时时钟显示。
std::string lwFormatLocalDateTimeSeconds(const LocalDateTime& value);

} // namespace parking

#endif
