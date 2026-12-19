/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "clock.h"

#include <ctime>
#include <iomanip>
#include <sstream>

namespace parking {

LocalDateTime::LocalDateTime()
    : year(0), month(0), day(0), hour(0), minute(0), second(0)
{
    // [lw] 默认时间无效，必须通过系统时钟函数填充。
}

LocalDateTime::LocalDateTime(int yearValue,
                             int monthValue,
                             int dayValue,
                             int hourValue,
                             int minuteValue,
                             int secondValue)
    : year(yearValue),
      month(monthValue),
      day(dayValue),
      hour(hourValue),
      minute(minuteValue),
      second(secondValue)
{
    // [lw] 该构造函数主要用于固定时间的显示格式测试。
}

TimeSeconds lwGetSystemTimeSeconds()
{
    // [lw] 程序正常运行时只从操作系统取时间，不允许用户手工覆盖。
    const std::time_t rawTime = std::time(NULL);
    if (rawTime == static_cast<std::time_t>(-1)) {
        return -1;
    }
    return static_cast<TimeSeconds>(rawTime);
}

bool lwConvertToLocalDateTime(TimeSeconds timestamp,
                              LocalDateTime* result,
                              std::string* reason)
{
    // [lw] 输出指针为空或时间戳为负时直接拒绝。
    if (result == NULL) {
        if (reason != NULL) {
            *reason = "date-time output must not be null";
        }
        return false;
    }
    if (timestamp < 0) {
        if (reason != NULL) {
            *reason = "timestamp must not be negative";
        }
        return false;
    }

    const std::time_t rawTime = static_cast<std::time_t>(timestamp);
    struct std::tm localTime;
    bool converted = false;

#if defined(_MSC_VER)
    // [lw] Visual Studio 使用带输出参数的安全本地时间转换。
    converted = localtime_s(&localTime, &rawTime) == 0;
#else
    // [lw] MinGW/GCC 使用标准 localtime，并立即复制结果。
    const struct std::tm* pointer = std::localtime(&rawTime);
    if (pointer != NULL) {
        localTime = *pointer;
        converted = true;
    }
#endif

    if (!converted) {
        if (reason != NULL) {
            *reason = "system time conversion failed";
        }
        return false;
    }

    result->year = localTime.tm_year + 1900;
    result->month = localTime.tm_mon + 1;
    result->day = localTime.tm_mday;
    result->hour = localTime.tm_hour;
    result->minute = localTime.tm_min;
    result->second = localTime.tm_sec;
    return true;
}

bool lwDateFromTimestamp(TimeSeconds timestamp,
                         CalendarDate* result,
                         std::string* reason)
{
    // [lw] 会员限制使用自然日，因此丢弃时分秒只保留日期。
    LocalDateTime dateTime;
    if (!lwConvertToLocalDateTime(timestamp, &dateTime, reason)) {
        return false;
    }
    if (result == NULL) {
        if (reason != NULL) {
            *reason = "calendar date output must not be null";
        }
        return false;
    }
    *result = CalendarDate(dateTime.year, dateTime.month, dateTime.day);
    return true;
}

std::string lwFormatLocalDateTime(const LocalDateTime& value)
{
    // [lw] 月日时分秒补两位，界面示例固定为 2026-12-18 13:08。
    std::ostringstream stream;
    stream << std::setfill('0')
           << std::setw(4) << value.year << '-'
           << std::setw(2) << value.month << '-'
           << std::setw(2) << value.day << ' '
           << std::setw(2) << value.hour << ':'
           << std::setw(2) << value.minute;
    return stream.str();
}

std::string lwFormatLocalDateTimeSeconds(const LocalDateTime& value)
{
    // [lw] 实时时钟需要秒级刷新，日期部分与既有年月日时分格式保持一致。
    std::ostringstream stream;
    stream << std::setfill('0')
           << std::setw(4) << value.year << '-'
           << std::setw(2) << value.month << '-'
           << std::setw(2) << value.day << ' '
           << std::setw(2) << value.hour << ':'
           << std::setw(2) << value.minute << ':'
           << std::setw(2) << value.second;
    return stream.str();
}

} // namespace parking
