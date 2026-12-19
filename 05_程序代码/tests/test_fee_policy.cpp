/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "fee_policy.h"

#include <iostream>
#include <string>

using namespace parking;

static int failures = 0;

// [lw] 费用测试统一比较整数分，避免浮点小数误差影响边界判断。
static void lwCheck(bool condition, const char* expression, int line)
{
    // [lw] 测试失败时定位到具体源码行。
    if (!condition) {
        std::cerr << "FAIL line " << line << ": "
                  << expression << std::endl;
        ++failures;
    }
}

#define LW_CHECK(expression) lwCheck((expression), #expression, __LINE__)

static void lwCheckFee(TimeSeconds seconds, MoneyCents expectedCents)
{
    // [lw] 每次只改变停车时长，收费参数始终使用项目规则 v1.0 默认值。
    FeePolicy policy;
    FeeBreakdown result = lwCalculateBaseFee(seconds, policy);
    LW_CHECK(result.applicable);
    LW_CHECK(result.ok);
    LW_CHECK(result.feeCents == expectedCents);
}

static void testFrozenBoundaryCases()
{
    // [lw] 覆盖免费边界、计费进位边界、封顶点和超过 24 小时周期。
    lwCheckFee(0, 0);
    lwCheckFee(20 * 60, 0);
    lwCheckFee(30 * 60, 0);
    lwCheckFee(30 * 60 + 1, 400);
    lwCheckFee(60 * 60, 400);
    lwCheckFee(60 * 60 + 1, 800);
    lwCheckFee(10 * 60 * 60 + 30 * 60, 8000);
    lwCheckFee(24 * 60 * 60, 8000);
    lwCheckFee(24 * 60 * 60 + 30 * 60, 8000);
    lwCheckFee(24 * 60 * 60 + 31 * 60, 8400);
    lwCheckFee(48 * 60 * 60, 16000);
}

static void testBreakdownAndCap()
{
    // [lw] 10小时30分时理论金额正好等于封顶点，不产生封顶减免。
    FeePolicy policy;
    FeeBreakdown capped =
        lwCalculateBaseFee(10 * 60 * 60 + 30 * 60, policy);
    LW_CHECK(capped.ok);
    LW_CHECK(capped.fullCycles == 0);
    LW_CHECK(capped.unitsInLastCycle == 20);
    LW_CHECK(capped.rawFeeCents == 8000);
    LW_CHECK(capped.feeCents == 8000);
    LW_CHECK(capped.capReductionCents == 0);

    // [lw] 完整24小时周期按80元封顶，理论金额高于实收金额。
    FeeBreakdown oneDay = lwCalculateBaseFee(24 * 60 * 60, policy);
    LW_CHECK(oneDay.ok);
    LW_CHECK(oneDay.fullCycles == 1);
    LW_CHECK(oneDay.remainderSeconds == 0);
    LW_CHECK(oneDay.rawFeeCents == 47 * 400);
    LW_CHECK(oneDay.feeCents == 8000);
    LW_CHECK(oneDay.capReductionCents == 10800);
}

static void testInvalidInputAndPolicy()
{
    // [lw] 非法时长不能伪装成免费 0 元。
    FeePolicy policy;
    FeeBreakdown negative = lwCalculateBaseFee(-1, policy);
    LW_CHECK(negative.applicable);
    LW_CHECK(!negative.ok);

    // [lw] 计费单位为 0 时必须阻止计算，避免除零。
    FeePolicy invalid;
    invalid.unitSeconds = 0;
    std::string reason;
    LW_CHECK(!lwValidateFeePolicy(invalid, &reason));
    LW_CHECK(!reason.empty());

    FeeBreakdown failed = lwCalculateBaseFee(3600, invalid);
    LW_CHECK(failed.applicable);
    LW_CHECK(!failed.ok);
}

static void testMoneyFormatting()
{
    // [lw] 金额显示固定保留两位小数。
    LW_CHECK(lwFormatYuan(0) == "0.00");
    LW_CHECK(lwFormatYuan(400) == "4.00");
    LW_CHECK(lwFormatYuan(1250) == "12.50");
    LW_CHECK(lwFormatYuan(-5) == "-0.05");
}

int main()
{
    // [lw] 每项测试均独立创建策略对象，互不修改状态。
    testFrozenBoundaryCases();
    testBreakdownAndCap();
    testInvalidInputAndPolicy();
    testMoneyFormatting();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed." << std::endl;
        return 1;
    }

    std::cout << "All fee policy tests passed." << std::endl;
    return 0;
}
