/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#ifndef PARKING_MEMBERSHIP_H
#define PARKING_MEMBERSHIP_H

#include "basic_types.h"
#include "fee_policy.h"

#include <string>
#include <vector>

namespace parking {

// [lw] 项目统一使用V1-V5五个等级。
enum MemberLevel {
    LEVEL_V1 = 1,
    LEVEL_V2 = 2,
    LEVEL_V3 = 3,
    LEVEL_V4 = 4,
    LEVEL_V5 = 5
};

// [lw] 只有正常状态账户可以使用会员权益。
enum MemberStatus {
    MEMBER_NORMAL,
    MEMBER_FROZEN,
    MEMBER_CANCELLED
};

// [lw] 每日次数和年度次数按结算日计算。
struct CalendarDate {
    int year;
    int month;
    int day;

    CalendarDate();
    CalendarDate(int yearValue, int monthValue, int dayValue);
};

struct Member {
    std::string id;
    MemberLevel level;
    MemberStatus status;
    int pearls;
    std::vector<std::string> boundPlates;

    Member();
};

// [lw] 只记录成功使用免费时长的次数，星点单独记录在结算结果中。
struct BenefitRecord {
    std::string memberId;
    std::string plate;
    CalendarDate date;
    int freeMinutes;
    int pearlsUsed;
    MoneyCents pearlDiscountCents;

    BenefitRecord();
};

// [lw] 一次会员结算的报价与执行结果。
struct MemberSettlementResult {
    bool ok;
    bool memberApplied;
    bool freeTimeApplied;
    bool dailyLimitReached;
    bool annualPlateLimitReached;
    MemberLevel level;
    int freeMinutesApplied;
    int pearlsUsed;
    int requestedPearlUnits;
    MoneyCents baseFeeBeforeMember;
    MoneyCents feeAfterFreeTime;
    MoneyCents pearlDiscountCents;
    MoneyCents finalFeeCents;
    std::string message;

    MemberSettlementResult();
};

/*
 * [lw] 会员资料和权益使用记录的内存管理模块。
 * 该模块不直接读写文件；后续持久层只需要保存 members_ 和 benefits_。
 */
class MembershipManager {
public:
    MembershipManager();

    // [lw] 新增会员并检查编号、等级、余额和绑定车牌合法性。
    bool lwAddMember(const std::string& memberId,
                     MemberLevel level,
                     int initialPearls,
                     const std::vector<std::string>& boundPlates,
                     std::string* reason);

    // [lw] 把已存在且未绑定其他会员的车牌加入指定会员。
    bool lwBindPlate(const std::string& memberId,
                     const std::string& plate,
                     std::string* reason);

    // [lw] 解除当前绑定；历史权益记录不删除，仍计入本年度次数。
    bool lwUnbindPlate(const std::string& memberId,
                       const std::string& plate,
                       std::string* reason);

    // [lw] 按结算车牌查找当前绑定会员。
    const Member* lwFindMemberByPlate(const std::string& plate) const;
    const Member* lwFindMemberById(const std::string& memberId) const;

    // [lw] 返回全部会员的只读列表，供界面显示和持久层保存。
    const std::vector<Member>& lwMembers() const;

    // [lw] 查询已经成功使用的免费时长记录，供测试和历史查询使用。
    const std::vector<BenefitRecord>& lwBenefitRecords() const;

    // [lw] 从文件恢复会员对象，保留原等级、状态、余额和绑定关系。
    bool lwImportMember(const Member& member, std::string* reason);

    // [lw] 从文件恢复权益记录；关联会员必须已经存在。
    bool lwImportBenefit(const BenefitRecord& record, std::string* reason);

    // [lw] 管理员增减星点余额，结果不得小于0。
    bool lwAdjustPearls(const std::string& memberId,
                        int delta,
                        std::string* reason);

    /*
     * [lw] 按车牌完成会员结算并立即更新账户状态。
     *
     * requestedPearlUnits 表示希望抵扣多少个“1元单位”，每单位消耗10星点。
     * useFreeTime=false 时只考虑星点，不占用会员免费时长权益。
     * 会员不存在、未绑定或状态异常时自动降级为普通车辆费用。
     */
    MemberSettlementResult lwSettleByPlate(
        const std::string& plate,
        TimeSeconds parkingSeconds,
        const CalendarDate& settlementDate,
        bool useFreeTime,
        int requestedPearlUnits,
        const FeePolicy& feePolicy);

private:
    std::vector<Member> members_;
    std::vector<BenefitRecord> benefits_;
};

// [lw] 返回等级对应免费分钟数：V1/V2为0，V3=120，V4=180，V5=360。
int lwFreeMinutesForLevel(MemberLevel level);

// [lw] 校验日期，正确识别闰年和每月天数。
bool lwIsValidCalendarDate(const CalendarDate& date);

} // namespace parking

#endif
