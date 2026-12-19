/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "clock.h"

#include <iostream>
#include <string>

using namespace parking;

static int failures = 0;

// [lw] 简单断言，失败输出源码行号。
static void lwCheck(bool condition, const char* expression, int line)
{
    // [lw] 测试不依赖第三方框架。
    if (!condition) {
        std::cerr << "FAIL line " << line << ": "
                  << expression << std::endl;
        ++failures;
    }
}

#define LW_CHECK(expression) lwCheck((expression), #expression, __LINE__)

static void testFixedFormatting()
{
    // [lw] 固定字段值验证补0和分钟精度显示。
    LocalDateTime value(2026, 12, 18, 13, 8, 42);
    LW_CHECK(lwFormatLocalDateTime(value) == "2026-12-18 13:08");
    LW_CHECK(lwFormatLocalDateTimeSeconds(value) ==
             "2026-12-18 13:08:42");
}

static void testCurrentSystemClock()
{
    // [lw] 当前系统时间应可读取，并能拆成合法日期时间。
    const TimeSeconds now = lwGetSystemTimeSeconds();
    LW_CHECK(now > 0);

    LocalDateTime value;
    std::string reason;
    LW_CHECK(lwConvertToLocalDateTime(now, &value, &reason));
    LW_CHECK(value.year >= 2020);
    LW_CHECK(value.month >= 1 && value.month <= 12);
    LW_CHECK(value.day >= 1 && value.day <= 31);
    LW_CHECK(value.hour >= 0 && value.hour <= 23);
    LW_CHECK(value.minute >= 0 && value.minute <= 59);
    LW_CHECK(value.second >= 0 && value.second <= 59);

    CalendarDate date;
    LW_CHECK(lwDateFromTimestamp(now, &date, &reason));
    LW_CHECK(lwIsValidCalendarDate(date));
    LW_CHECK(date.year == value.year);
    LW_CHECK(date.month == value.month);
    LW_CHECK(date.day == value.day);
}

static void testInvalidTimestamp()
{
    // [lw] 负时间戳不是有效系统时间。
    LocalDateTime value;
    std::string reason;
    LW_CHECK(!lwConvertToLocalDateTime(-1, &value, &reason));
    LW_CHECK(!reason.empty());
}

int main()
{
    // [lw] 覆盖固定格式、真实系统时间和非法时间戳。
    testFixedFormatting();
    testCurrentSystemClock();
    testInvalidTimestamp();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed." << std::endl;
        return 1;
    }

    std::cout << "All clock tests passed." << std::endl;
    return 0;
}
