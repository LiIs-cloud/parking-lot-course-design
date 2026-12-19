/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#ifndef PARKING_BASIC_TYPES_H
#define PARKING_BASIC_TYPES_H

// TDM-GCC 4.8 在标准库头文件加载后才提供 __int64 内建类型。
#include <string>

namespace parking {

// [lw] 时间统一按秒保存，避免界面显示分钟时丢失边界精度。
#if defined(_MSC_VER) || defined(__MINGW32__)
typedef __int64 TimeSeconds;
#else
typedef long long TimeSeconds;
#endif

// [lw] 金额统一按整数“分”计算，不直接使用 double 累计费用。
typedef TimeSeconds MoneyCents;

// 表示尚未产生的时间，例如便道车辆的正式入场时间。
const TimeSeconds NO_TIME = -1;

} // namespace parking

#endif
