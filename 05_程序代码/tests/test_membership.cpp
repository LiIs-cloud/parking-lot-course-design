/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "membership.h"

#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace parking;

static int failures = 0;
static const char* LW_SU = "\xE8\x8B\x8F";

// [lw] 生成测试用普通民用号牌。
static std::string lwPlate(int serial)
{
    // [lw] 与核心测试保持相同格式：苏A + 五位序号。
    std::ostringstream stream;
    stream << "A" << std::setw(5) << std::setfill('0') << serial;
    return std::string(LW_SU) + stream.str();
}

// [lw] 简单断言函数，失败时输出源码行号。
static void lwCheck(bool condition, const char* expression, int line)
{
    // [lw] 测试不依赖额外框架。
    if (!condition) {
        std::cerr << "FAIL line " << line << ": "
                  << expression << std::endl;
        ++failures;
    }
}

#define LW_CHECK(expression) lwCheck((expression), #expression, __LINE__)

static void testLevelFreeMinutesAndDate()
{
    // [lw] 验证统一后的V1-V5等级参数。
    LW_CHECK(lwFreeMinutesForLevel(LEVEL_V1) == 0);
    LW_CHECK(lwFreeMinutesForLevel(LEVEL_V2) == 0);
    LW_CHECK(lwFreeMinutesForLevel(LEVEL_V3) == 120);
    LW_CHECK(lwFreeMinutesForLevel(LEVEL_V4) == 180);
    LW_CHECK(lwFreeMinutesForLevel(LEVEL_V5) == 360);

    // [lw] 日期需要正确处理大小月和闰年。
    LW_CHECK(lwIsValidCalendarDate(CalendarDate(2026, 12, 18)));
    LW_CHECK(lwIsValidCalendarDate(CalendarDate(2024, 2, 29)));
    LW_CHECK(!lwIsValidCalendarDate(CalendarDate(2025, 2, 29)));
    LW_CHECK(!lwIsValidCalendarDate(CalendarDate(2026, 4, 31)));
    LW_CHECK(!lwIsValidCalendarDate(CalendarDate(2026, 13, 1)));
}

static void testV3FreeTimeDailyAndAnnualReuse()
{
    const std::string p1 = lwPlate(1);
    std::vector<std::string> bound;
    bound.push_back(p1);

    MembershipManager manager;
    std::string reason;
    LW_CHECK(manager.lwAddMember("M001",
                                 LEVEL_V3,
                                 0,
                                 bound,
                                 &reason));

    FeePolicy policy;
    const CalendarDate firstDay(2026, 12, 18);

    // [lw] 停车180分钟，V3先免120分钟；剩余60分钟重新计费为4元。
    MemberSettlementResult first =
        manager.lwSettleByPlate(p1,
                                180 * 60,
                                firstDay,
                                true,
                                0,
                                policy);
    LW_CHECK(first.ok);
    LW_CHECK(first.memberApplied);
    LW_CHECK(first.freeTimeApplied);
    LW_CHECK(first.freeMinutesApplied == 120);
    LW_CHECK(first.baseFeeBeforeMember == 2000);
    LW_CHECK(first.feeAfterFreeTime == 400);
    LW_CHECK(first.finalFeeCents == 400);
    LW_CHECK(manager.lwBenefitRecords().size() == 1);

    // [lw] 同一车牌同一天第二次请求免费时长时，只按普通费用结算。
    MemberSettlementResult second =
        manager.lwSettleByPlate(p1,
                                180 * 60,
                                firstDay,
                                true,
                                0,
                                policy);
    LW_CHECK(second.ok);
    LW_CHECK(second.dailyLimitReached);
    LW_CHECK(!second.freeTimeApplied);
    LW_CHECK(second.finalFeeCents == 2000);
    LW_CHECK(manager.lwBenefitRecords().size() == 1);

    // [lw] 次日同一车牌可以再次使用，并写入第二条权益记录。
    MemberSettlementResult nextDay =
        manager.lwSettleByPlate(p1,
                                180 * 60,
                                CalendarDate(2026, 12, 19),
                                true,
                                0,
                                policy);
    LW_CHECK(nextDay.ok);
    LW_CHECK(nextDay.freeTimeApplied);
    LW_CHECK(nextDay.finalFeeCents == 400);
    LW_CHECK(manager.lwBenefitRecords().size() == 2);
}

static void testPearlDeduction()
{
    const std::string p2 = lwPlate(2);
    std::vector<std::string> bound;
    bound.push_back(p2);

    MembershipManager manager;
    std::string reason;
    // [lw] 35星点只能先组成3个10的整数倍，剩余5不能参与抵扣。
    LW_CHECK(manager.lwAddMember("M002",
                                 LEVEL_V1,
                                 35,
                                 bound,
                                 &reason));

    FeePolicy policy;
    MemberSettlementResult result =
        manager.lwSettleByPlate(p2,
                                60 * 60,
                                CalendarDate(2026, 12, 18),
                                true,
                                3,
                                policy);
    LW_CHECK(result.ok);
    LW_CHECK(result.memberApplied);
    LW_CHECK(!result.freeTimeApplied);
    LW_CHECK(result.feeAfterFreeTime == 400);
    LW_CHECK(result.pearlsUsed == 30);
    LW_CHECK(result.pearlDiscountCents == 300);
    LW_CHECK(result.finalFeeCents == 100);

    const Member* member = manager.lwFindMemberById("M002");
    LW_CHECK(member != NULL);
    LW_CHECK(member->pearls == 5);
    LW_CHECK(manager.lwBenefitRecords().size() == 1);

    // [lw] 非法负数抵扣请求必须失败，且不能修改余额。
    MemberSettlementResult invalid =
        manager.lwSettleByPlate(p2,
                                60 * 60,
                                CalendarDate(2026, 12, 18),
                                false,
                                -1,
                                policy);
    LW_CHECK(!invalid.ok);
    LW_CHECK(member->pearls == 5);
}

static void testV5FreeTimeAndOrdinaryFallback()
{
    const std::string p3 = lwPlate(3);
    std::vector<std::string> bound;
    bound.push_back(p3);
    MembershipManager manager;
    std::string reason;
    LW_CHECK(manager.lwAddMember("M003",
                                 LEVEL_V5,
                                 0,
                                 bound,
                                 &reason));

    FeePolicy policy;
    // [lw] V5免360分钟，停车400分钟只对剩余40分钟重新计费。
    MemberSettlementResult result =
        manager.lwSettleByPlate(p3,
                                400 * 60,
                                CalendarDate(2026, 12, 18),
                                true,
                                0,
                                policy);
    LW_CHECK(result.ok);
    LW_CHECK(result.freeMinutesApplied == 360);
    LW_CHECK(result.feeAfterFreeTime == 400);
    LW_CHECK(result.finalFeeCents == 400);

    // [lw] 未绑定会员的合法车牌按普通60分钟费用4元结算。
    const std::string p4 = lwPlate(4);
    MemberSettlementResult ordinary =
        manager.lwSettleByPlate(p4,
                                60 * 60,
                                CalendarDate(2026, 12, 18),
                                true,
                                10,
                                policy);
    LW_CHECK(ordinary.ok);
    LW_CHECK(!ordinary.memberApplied);
    LW_CHECK(ordinary.finalFeeCents == 400);
}

static void testAnnualSixDistinctPlates()
{
    MembershipManager manager;
    std::string reason;
    std::vector<std::string> noPlates;
    LW_CHECK(manager.lwAddMember("M004",
                                 LEVEL_V3,
                                 0,
                                 noPlates,
                                 &reason));

    FeePolicy policy;
    const std::string firstPlate = lwPlate(500);

    // [lw] 依次解绑再绑定，验证一年最多6个不同车牌使用免费时长。
    for (int i = 0; i < 6; ++i) {
        const std::string plate = lwPlate(500 + i);
        LW_CHECK(manager.lwBindPlate("M004", plate, &reason));
        MemberSettlementResult used =
            manager.lwSettleByPlate(plate,
                                    60 * 60,
                                    CalendarDate(2026, 12, 1 + i),
                                    true,
                                    0,
                                    policy);
        LW_CHECK(used.ok);
        LW_CHECK(used.freeTimeApplied);
        LW_CHECK(used.finalFeeCents == 0);
        LW_CHECK(manager.lwUnbindPlate("M004", plate, &reason));
    }
    LW_CHECK(manager.lwBenefitRecords().size() == 6);

    // [lw] 第七个新牌照不能再享受免费时长。
    const std::string seventh = lwPlate(506);
    LW_CHECK(manager.lwBindPlate("M004", seventh, &reason));
    MemberSettlementResult blocked =
        manager.lwSettleByPlate(seventh,
                                60 * 60,
                                CalendarDate(2026, 12, 10),
                                true,
                                0,
                                policy);
    LW_CHECK(blocked.ok);
    LW_CHECK(blocked.annualPlateLimitReached);
    LW_CHECK(!blocked.freeTimeApplied);
    LW_CHECK(blocked.finalFeeCents == 400);

    // [lw] 年内已经用过权益的旧车牌再次绑定，不增加不同车牌计数。
    LW_CHECK(manager.lwUnbindPlate("M004", seventh, &reason));
    LW_CHECK(manager.lwBindPlate("M004", firstPlate, &reason));
    MemberSettlementResult reused =
        manager.lwSettleByPlate(firstPlate,
                                60 * 60,
                                CalendarDate(2026, 12, 11),
                                true,
                                0,
                                policy);
    LW_CHECK(reused.ok);
    LW_CHECK(reused.freeTimeApplied);
    LW_CHECK(reused.finalFeeCents == 0);
}

int main()
{
    // [lw] 覆盖等级参数、免费时长叠加、每日限制、年度车牌数、星点和普通降级。
    testLevelFreeMinutesAndDate();
    testV3FreeTimeDailyAndAnnualReuse();
    testPearlDeduction();
    testV5FreeTimeAndOrdinaryFallback();
    testAnnualSixDistinctPlates();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed." << std::endl;
        return 1;
    }

    std::cout << "All membership tests passed." << std::endl;
    return 0;
}
