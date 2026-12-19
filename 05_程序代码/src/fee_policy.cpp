/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "fee_policy.h"

#include <iomanip>
#include <sstream>

namespace parking {

namespace {

// [lw] 计算一个不足 24 小时周期内的计费单位数。
int lwUnitsInsideCycle(TimeSeconds duration,
                       const FeePolicy& policy)
{
    // [lw] 免费时段内不进入计费单位。
    if (duration <= policy.freeSeconds) {
        return 0;
    }

    // [lw] 超过免费时段的部分按计费单位向上取整。
    const TimeSeconds billableSeconds = duration - policy.freeSeconds;
    return static_cast<int>(
        (billableSeconds + policy.unitSeconds - 1) / policy.unitSeconds);
}

// [lw] 计算一个周期内应用封顶前的金额。
MoneyCents lwRawCycleFee(TimeSeconds duration,
                        const FeePolicy& policy,
                        int* units)
{
    // [lw] 这里只计算理论金额，封顶处理由外层统一完成。
    const int unitCount = lwUnitsInsideCycle(duration, policy);
    if (units != NULL) {
        *units = unitCount;
    }
    return static_cast<MoneyCents>(unitCount) * policy.unitPriceCents;
}

} // namespace

FeePolicy::FeePolicy()
    : freeSeconds(1800),
      unitSeconds(1800),
      unitPriceCents(400),
      capCents(8000),
      cycleSeconds(86400)
{
    // [lw] 默认参数即项目规则 v1.0 的冻结参数。
}

FeeBreakdown::FeeBreakdown()
    : applicable(false),
      ok(false),
      message(),
      fullCycles(0),
      remainderSeconds(0),
      unitsInLastCycle(0),
      rawFeeCents(0),
      feeCents(0),
      capReductionCents(0)
{
    // [lw] 默认不可用，只有成功进入收费函数后才标记 applicable。
}

bool lwValidateFeePolicy(const FeePolicy& policy, std::string* reason)
{
    // [lw] 对每个参与除法、乘法和封顶逻辑的字段进行范围检查。
    if (policy.freeSeconds < 0) {
        if (reason != NULL) {
            *reason = "free seconds must not be negative";
        }
        return false;
    }
    if (policy.unitSeconds <= 0) {
        if (reason != NULL) {
            *reason = "unit seconds must be greater than zero";
        }
        return false;
    }
    if (policy.unitPriceCents < 0 || policy.capCents < 0) {
        if (reason != NULL) {
            *reason = "price and cap must not be negative";
        }
        return false;
    }
    if (policy.cycleSeconds <= 0) {
        if (reason != NULL) {
            *reason = "cycle seconds must be greater than zero";
        }
        return false;
    }
    return true;
}

FeeBreakdown lwCalculateBaseFee(TimeSeconds parkingSeconds,
                               const FeePolicy& policy)
{
    FeeBreakdown result;
    result.applicable = true;

    // [lw] 时间或策略不合法时直接失败，不返回看似正常的 0 元结果。
    if (parkingSeconds < 0) {
        result.message = "parking seconds must not be negative";
        return result;
    }

    std::string policyReason;
    if (!lwValidateFeePolicy(policy, &policyReason)) {
        result.message = policyReason;
        return result;
    }

    /*
     * [lw] 每连续 24 小时作为一个周期。
     * 完整周期直接按封顶金额计费，余段重新执行免费与半小时进位规则。
     */
    result.fullCycles =
        static_cast<int>(parkingSeconds / policy.cycleSeconds);
    result.remainderSeconds = parkingSeconds % policy.cycleSeconds;

    int fullCycleUnits = 0;
    const MoneyCents oneFullCycleRaw =
        lwRawCycleFee(policy.cycleSeconds, policy, &fullCycleUnits);
    const MoneyCents remainderRaw =
        lwRawCycleFee(result.remainderSeconds,
                      policy,
                      &result.unitsInLastCycle);

    result.rawFeeCents =
        static_cast<MoneyCents>(result.fullCycles) * oneFullCycleRaw +
        remainderRaw;

    const MoneyCents fullCyclesFee =
        static_cast<MoneyCents>(result.fullCycles) * policy.capCents;
    const MoneyCents remainderFee =
        remainderRaw < policy.capCents ? remainderRaw : policy.capCents;

    result.feeCents = fullCyclesFee + remainderFee;
    result.capReductionCents = result.rawFeeCents - result.feeCents;
    result.ok = true;
    result.message = "base fee calculated";
    return result;
}

std::string lwFormatYuan(MoneyCents amountCents)
{
    // [lw] 负数不允许作为正常停车金额，格式化时保留负号便于测试报错。
    const bool negative = amountCents < 0;
    const MoneyCents absoluteValue = negative ? -amountCents : amountCents;

    std::ostringstream stream;
    if (negative) {
        stream << '-';
    }
    stream << (absoluteValue / 100)
           << '.'
           << std::setw(2)
           << std::setfill('0')
           << static_cast<int>(absoluteValue % 100);
    return stream.str();
}

} // namespace parking
