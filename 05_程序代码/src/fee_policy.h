/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#ifndef PARKING_FEE_POLICY_H
#define PARKING_FEE_POLICY_H

#include "basic_types.h"

#include <string>

namespace parking {

/*
 * [lw] 基础收费参数。
 *
 * 默认值来自《停车场管理系统项目规则 v1.0》：
 * 前 30 分钟免费，之后每 30 分钟 4 元，每个连续 24 小时周期最高 80 元。
 */
struct FeePolicy {
    TimeSeconds freeSeconds;
    TimeSeconds unitSeconds;
    MoneyCents unitPriceCents;
    MoneyCents capCents;
    TimeSeconds cycleSeconds;

    FeePolicy();
};

// [lw] 一次基础收费计算的完整明细，后续可用于控制台显示和历史记录保存。
struct FeeBreakdown {
    bool applicable;             // false 表示本次操作没有产生停车费计算
    bool ok;                     // 计算是否成功
    std::string message;         // 失败原因或成功说明
    int fullCycles;              // 已满的完整 24 小时周期数
    TimeSeconds remainderSeconds;// 最后一个不足 24 小时的余段
    int unitsInLastCycle;        // 余段占用的半小时计费单位数
    MoneyCents rawFeeCents;      // 应用封顶前的理论费用
    MoneyCents feeCents;         // 应用封顶后的基础停车费
    MoneyCents capReductionCents;// 封顶减少的金额

    FeeBreakdown();
};

// [lw] 校验收费参数，避免除零、负数或非法周期进入计算。
bool lwValidateFeePolicy(const FeePolicy& policy, std::string* reason);

// [lw] 基础收费：停车秒数 -> 整数分，不包含会员免费时长和星点。
FeeBreakdown lwCalculateBaseFee(TimeSeconds parkingSeconds,
                               const FeePolicy& policy);

// [lw] 把整数分格式化为两位小数的元金额字符串，例如 400 -> "4.00"。
std::string lwFormatYuan(MoneyCents amountCents);

} // namespace parking

#endif
