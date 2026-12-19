/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "membership.h"
#include "plate_validator.h"

#include <set>

namespace parking {

namespace {

// [lw] 判断两个日期是否同一天，用于每日一次限制。
bool lwSameDay(const CalendarDate& left, const CalendarDate& right)
{
    // [lw] 年月日三项全部相同才算同一自然日。
    return left.year == right.year &&
           left.month == right.month &&
           left.day == right.day;
}

// [lw] 查找成员在数组中可修改的下标，未找到返回 -1。
int lwFindMemberIndex(const std::vector<Member>& members,
                      const std::string& memberId)
{
    // [lw] 本项目会员数量较小，顺序查找足够直观。
    for (std::size_t i = 0; i < members.size(); ++i) {
        if (members[i].id == memberId) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// [lw] 检查车牌是否已经绑定在任一会员名下。
bool lwPlateAlreadyBound(const std::vector<Member>& members,
                         const std::string& plate)
{
    // [lw] 一个有效车牌同一时刻只能绑定一个账户。
    for (std::size_t i = 0; i < members.size(); ++i) {
        for (std::size_t j = 0;
             j < members[i].boundPlates.size();
             ++j) {
            if (members[i].boundPlates[j] == plate) {
                return true;
            }
        }
    }
    return false;
}

// [lw] 判断指定会员当年是否已经给该车牌使用过免费时长。
bool lwPlateUsedInYear(const std::vector<BenefitRecord>& records,
                       const std::string& memberId,
                       const std::string& plate,
                       int year)
{
    // [lw] 同车牌每年多次入场不重复计入“不同车牌”数量。
    for (std::size_t i = 0; i < records.size(); ++i) {
        if (records[i].memberId == memberId &&
            records[i].plate == plate &&
            records[i].date.year == year &&
            records[i].freeMinutes > 0) {
            return true;
        }
    }
    return false;
}

// [lw] 统计该会员本年度已经成功享受免费时长的不同车牌数。
int lwDistinctPlatesUsedInYear(
    const std::vector<BenefitRecord>& records,
    const std::string& memberId,
    int year)
{
    // [lw] 使用set去重，避免同一车牌多次使用被重复计数。
    std::set<std::string> plates;
    for (std::size_t i = 0; i < records.size(); ++i) {
        if (records[i].memberId == memberId &&
            records[i].date.year == year &&
            records[i].freeMinutes > 0) {
            plates.insert(records[i].plate);
        }
    }
    return static_cast<int>(plates.size());
}

// [lw] 判断会员在结算日是否已经用过免费时长。
bool lwUsedOnDay(const std::vector<BenefitRecord>& records,
                 const std::string& memberId,
                 const std::string& plate,
                 const CalendarDate& date)
{
    // [lw] 限制维度是会员账户、车牌、自然日三个条件同时相同。
    for (std::size_t i = 0; i < records.size(); ++i) {
        if (records[i].memberId == memberId &&
            records[i].plate == plate &&
            lwSameDay(records[i].date, date) &&
            records[i].freeMinutes > 0) {
            return true;
        }
    }
    return false;
}

} // namespace

CalendarDate::CalendarDate()
    : year(0), month(0), day(0)
{
    // [lw] 默认日期无效，必须显式传入真实结算日。
}

CalendarDate::CalendarDate(int yearValue,
                           int monthValue,
                           int dayValue)
    : year(yearValue), month(monthValue), day(dayValue)
{
    // [lw] 只保存年月日，时间部分由停车时长单独计算。
}

Member::Member()
    : id(),
      level(LEVEL_V1),
      status(MEMBER_NORMAL),
      pearls(0),
      boundPlates()
{
    // [lw] 默认账户无绑定车牌且余额为0。
}

BenefitRecord::BenefitRecord()
    : memberId(),
      plate(),
      date(),
      freeMinutes(0),
      pearlsUsed(0),
      pearlDiscountCents(0)
{
    // [lw] 默认记录没有产生任何权益扣减。
}

MemberSettlementResult::MemberSettlementResult()
    : ok(false),
      memberApplied(false),
      freeTimeApplied(false),
      dailyLimitReached(false),
      annualPlateLimitReached(false),
      level(LEVEL_V1),
      freeMinutesApplied(0),
      pearlsUsed(0),
      requestedPearlUnits(0),
      baseFeeBeforeMember(0),
      feeAfterFreeTime(0),
      pearlDiscountCents(0),
      finalFeeCents(0),
      message()
{
    // [lw] 默认按未结算处理。
}

MembershipManager::MembershipManager()
    : members_(), benefits_()
{
    // [lw] 初始状态没有会员和权益记录。
}

int lwFreeMinutesForLevel(MemberLevel level)
{
    // [lw] 等级免费时长集中在一处，避免各结算分支写死数字。
    switch (level) {
    case LEVEL_V3:
        return 120;
    case LEVEL_V4:
        return 180;
    case LEVEL_V5:
        return 360;
    default:
        return 0;
    }
}

bool lwIsValidCalendarDate(const CalendarDate& date)
{
    // [lw] 年份从1开始，月份限定1-12，日再按月校验。
    if (date.year < 1 || date.month < 1 || date.month > 12) {
        return false;
    }
    static const int monthDays[] = {
        31, 28, 31, 30, 31, 30,
        31, 31, 30, 31, 30, 31
    };
    int maxDay = monthDays[date.month - 1];
    if (date.month == 2) {
        const bool leap =
            (date.year % 400 == 0) ||
            (date.year % 4 == 0 && date.year % 100 != 0);
        if (leap) {
            maxDay = 29;
        }
    }
    return date.day >= 1 && date.day <= maxDay;
}

bool MembershipManager::lwAddMember(
    const std::string& memberId,
    MemberLevel level,
    int initialPearls,
    const std::vector<std::string>& boundPlates,
    std::string* reason)
{
    // [lw] 新增前检查会员编号、等级和非负余额。
    if (memberId.empty()) {
        if (reason != NULL) {
            *reason = "member id must not be empty";
        }
        return false;
    }
    if (lwFindMemberIndex(members_, memberId) >= 0) {
        if (reason != NULL) {
            *reason = "member id already exists";
        }
        return false;
    }
    if (level < LEVEL_V1 || level > LEVEL_V5) {
        if (reason != NULL) {
            *reason = "member level is invalid";
        }
        return false;
    }
    if (initialPearls < 0) {
        if (reason != NULL) {
            *reason = "pearl balance must not be negative";
        }
        return false;
    }
    if (boundPlates.size() > 6) {
        if (reason != NULL) {
            *reason = "member cannot bind more than six plates";
        }
        return false;
    }

    Member member;
    member.id = memberId;
    member.level = level;
    member.status = MEMBER_NORMAL;
    member.pearls = initialPearls;

    // [lw] 新增前先验证全部车牌，任何一项失败都不修改成员数组。
    for (std::size_t i = 0; i < boundPlates.size(); ++i) {
        PlateValidationResult plateResult =
            lwValidatePlateUtf8(boundPlates[i]);
        if (!plateResult.ok) {
            if (reason != NULL) {
                *reason = plateResult.message;
            }
            return false;
        }
        if (lwPlateAlreadyBound(members_, plateResult.normalized)) {
            if (reason != NULL) {
                *reason = "plate is already bound to another member";
            }
            return false;
        }
        for (std::size_t j = 0; j < member.boundPlates.size(); ++j) {
            if (member.boundPlates[j] == plateResult.normalized) {
                if (reason != NULL) {
                    *reason = "duplicate plate in member binding";
                }
                return false;
            }
        }
        member.boundPlates.push_back(plateResult.normalized);
    }

    members_.push_back(member);
    return true;
}

bool MembershipManager::lwBindPlate(const std::string& memberId,
                                    const std::string& plate,
                                    std::string* reason)
{
    // [lw] 绑定操作同时检查会员存在、最多6辆和车牌唯一归属。
    const int index = lwFindMemberIndex(members_, memberId);
    if (index < 0) {
        if (reason != NULL) {
            *reason = "member does not exist";
        }
        return false;
    }
    PlateValidationResult plateResult = lwValidatePlateUtf8(plate);
    if (!plateResult.ok) {
        if (reason != NULL) {
            *reason = plateResult.message;
        }
        return false;
    }
    if (lwPlateAlreadyBound(members_, plateResult.normalized)) {
        if (reason != NULL) {
            *reason = "plate is already bound to a member";
        }
        return false;
    }
    if (members_[index].boundPlates.size() >= 6) {
        if (reason != NULL) {
            *reason = "member cannot bind more than six plates";
        }
        return false;
    }
    members_[index].boundPlates.push_back(plateResult.normalized);
    return true;
}

bool MembershipManager::lwUnbindPlate(const std::string& memberId,
                                      const std::string& plate,
                                      std::string* reason)
{
    // [lw] 解绑只影响当前账户，不抹去当年已经产生的权益记录。
    const int index = lwFindMemberIndex(members_, memberId);
    if (index < 0) {
        if (reason != NULL) {
            *reason = "member does not exist";
        }
        return false;
    }
    PlateValidationResult plateResult = lwValidatePlateUtf8(plate);
    if (!plateResult.ok) {
        if (reason != NULL) {
            *reason = plateResult.message;
        }
        return false;
    }
    std::vector<std::string>& plates = members_[index].boundPlates;
    for (std::vector<std::string>::iterator it = plates.begin();
         it != plates.end();
         ++it) {
        if (*it == plateResult.normalized) {
            plates.erase(it);
            return true;
        }
    }
    if (reason != NULL) {
        *reason = "plate is not bound to this member";
    }
    return false;
}

const Member* MembershipManager::lwFindMemberByPlate(
    const std::string& plate) const
{
    // [lw] 先规范化输入，保证查询与保存使用同一种车牌写法。
    PlateValidationResult plateResult = lwValidatePlateUtf8(plate);
    if (!plateResult.ok) {
        return NULL;
    }
    for (std::size_t i = 0; i < members_.size(); ++i) {
        for (std::size_t j = 0;
             j < members_[i].boundPlates.size();
             ++j) {
            if (members_[i].boundPlates[j] ==
                plateResult.normalized) {
                return &members_[i];
            }
        }
    }
    return NULL;
}

const Member* MembershipManager::lwFindMemberById(
    const std::string& memberId) const
{
    // [lw] 按唯一编号查找账户。
    const int index = lwFindMemberIndex(members_, memberId);
    return index >= 0 ? &members_[index] : NULL;
}

const std::vector<Member>& MembershipManager::lwMembers() const
{
    // [lw] 以只读方式提供会员列表。
    return members_;
}

const std::vector<BenefitRecord>&
MembershipManager::lwBenefitRecords() const
{
    // [lw] 返回只读引用，外部不能绕过结算函数伪造使用记录。
    return benefits_;
}

bool MembershipManager::lwImportMember(const Member& member,
                                       std::string* reason)
{
    // [lw] 导入时复用新增会员的约束，同时允许恢复冻结或注销状态。
    if (member.id.empty() ||
        member.level < LEVEL_V1 ||
        member.level > LEVEL_V5 ||
        member.pearls < 0 ||
        (member.status != MEMBER_NORMAL &&
         member.status != MEMBER_FROZEN &&
         member.status != MEMBER_CANCELLED) ||
        member.boundPlates.size() > 6) {
        if (reason != NULL) {
            *reason = "stored member fields are invalid";
        }
        return false;
    }
    if (lwFindMemberIndex(members_, member.id) >= 0) {
        if (reason != NULL) {
            *reason = "duplicate member id in file";
        }
        return false;
    }

    Member normalized = member;
    normalized.boundPlates.clear();
    for (std::size_t i = 0; i < member.boundPlates.size(); ++i) {
        PlateValidationResult plateResult =
            lwValidatePlateUtf8(member.boundPlates[i]);
        if (!plateResult.ok ||
            plateResult.normalized != member.boundPlates[i]) {
            if (reason != NULL) {
                *reason = "stored plate binding is invalid or not normalized";
            }
            return false;
        }
        if (lwPlateAlreadyBound(members_, plateResult.normalized)) {
            if (reason != NULL) {
                *reason = "stored plate is bound to more than one member";
            }
            return false;
        }
        for (std::size_t j = 0;
             j < normalized.boundPlates.size();
             ++j) {
            if (normalized.boundPlates[j] ==
                plateResult.normalized) {
                if (reason != NULL) {
                    *reason = "duplicate plate in stored member";
                }
                return false;
            }
        }
        normalized.boundPlates.push_back(plateResult.normalized);
    }
    members_.push_back(normalized);
    return true;
}

bool MembershipManager::lwImportBenefit(const BenefitRecord& record,
                                        std::string* reason)
{
    // [lw] 权益记录必须指向已存在的会员和合法日期。
    if (lwFindMemberIndex(members_, record.memberId) < 0) {
        if (reason != NULL) {
            *reason = "benefit references an unknown member";
        }
        return false;
    }
    PlateValidationResult plateResult =
        lwValidatePlateUtf8(record.plate);
    if (!plateResult.ok ||
        plateResult.normalized != record.plate ||
        !lwIsValidCalendarDate(record.date) ||
        record.freeMinutes < 0 ||
        record.pearlsUsed < 0 ||
        record.pearlsUsed % 10 != 0 ||
        record.pearlDiscountCents < 0) {
        if (reason != NULL) {
            *reason = "stored benefit fields are invalid";
        }
        return false;
    }
    benefits_.push_back(record);
    return true;
}

bool MembershipManager::lwAdjustPearls(const std::string& memberId,
                                       int delta,
                                       std::string* reason)
{
    // [lw] 余额不能因调整变成负数。
    const int index = lwFindMemberIndex(members_, memberId);
    if (index < 0) {
        if (reason != NULL) {
            *reason = "member does not exist";
        }
        return false;
    }
    const int updated = members_[index].pearls + delta;
    if (updated < 0) {
        if (reason != NULL) {
            *reason = "pearl balance would become negative";
        }
        return false;
    }
    members_[index].pearls = updated;
    return true;
}

MemberSettlementResult MembershipManager::lwSettleByPlate(
    const std::string& plate,
    TimeSeconds parkingSeconds,
    const CalendarDate& settlementDate,
    bool useFreeTime,
    int requestedPearlUnits,
    const FeePolicy& feePolicy)
{
    MemberSettlementResult result;
    result.requestedPearlUnits = requestedPearlUnits;

    // [lw] 负的抵扣单位属于非法输入，不能静默当作0处理。
    if (requestedPearlUnits < 0) {
        result.message = "requested pearl units must not be negative";
        return result;
    }
    if (!lwIsValidCalendarDate(settlementDate)) {
        result.message = "settlement date is invalid";
        return result;
    }

    FeeBreakdown base = lwCalculateBaseFee(parkingSeconds, feePolicy);
    if (!base.ok) {
        result.message = base.message;
        return result;
    }
    result.baseFeeBeforeMember = base.feeCents;
    result.feeAfterFreeTime = base.feeCents;
    result.finalFeeCents = base.feeCents;
    result.ok = true;

    PlateValidationResult plateResult = lwValidatePlateUtf8(plate);
    const Member* member =
        plateResult.ok
            ? lwFindMemberByPlate(plateResult.normalized)
            : NULL;

    // [lw] 无会员、车牌非法、未绑定或账户非正常时按普通车辆结算。
    if (member == NULL || member->status != MEMBER_NORMAL) {
        result.message = "ordinary vehicle rate applied";
        return result;
    }

    const int memberIndex =
        lwFindMemberIndex(members_, member->id);
    Member& mutableMember = members_[memberIndex];
    result.memberApplied = true;
    result.level = mutableMember.level;

    int freeMinutes = 0;
    const int levelFreeMinutes =
        lwFreeMinutesForLevel(mutableMember.level);

    if (useFreeTime && levelFreeMinutes > 0) {
        // [lw] 每日一次和年度不同车牌上限都只在实际使用免费时长时检查。
        if (lwUsedOnDay(benefits_,
                        mutableMember.id,
                        plateResult.normalized,
                        settlementDate)) {
            result.dailyLimitReached = true;
        } else if (!lwPlateUsedInYear(benefits_,
                                      mutableMember.id,
                                      plateResult.normalized,
                                      settlementDate.year) &&
                   lwDistinctPlatesUsedInYear(
                       benefits_,
                       mutableMember.id,
                       settlementDate.year) >= 6) {
            result.annualPlateLimitReached = true;
        } else {
            freeMinutes = levelFreeMinutes;
            result.freeTimeApplied = true;
        }
    }

    // [lw] 会员免费时长抵扣的是停车秒数，余段按普通规则重新计算。
    const TimeSeconds freeSeconds =
        static_cast<TimeSeconds>(freeMinutes) * 60;
    const TimeSeconds remainingSeconds =
        parkingSeconds > freeSeconds
            ? parkingSeconds - freeSeconds
            : 0;
    FeeBreakdown afterFree =
        lwCalculateBaseFee(remainingSeconds, feePolicy);
    if (!afterFree.ok) {
        result.ok = false;
        result.message = afterFree.message;
        return result;
    }
    result.freeMinutesApplied = freeMinutes;
    result.feeAfterFreeTime = afterFree.feeCents;

    /*
     * [lw] 每10星点抵扣1元。
     * 实际单位数取“用户请求、余额可付、费用可抵”三者的最小值。
     */
    const int balanceUnits = mutableMember.pearls / 10;
    const int feeUnits =
        static_cast<int>(afterFree.feeCents / 100);
    int actualUnits = requestedPearlUnits;
    if (actualUnits > balanceUnits) {
        actualUnits = balanceUnits;
    }
    if (actualUnits > feeUnits) {
        actualUnits = feeUnits;
    }
    if (actualUnits < 0) {
        actualUnits = 0;
    }

    result.pearlsUsed = actualUnits * 10;
    result.pearlDiscountCents =
        static_cast<MoneyCents>(actualUnits) * 100;
    result.finalFeeCents =
        afterFree.feeCents - result.pearlDiscountCents;
    result.message = "member settlement completed";

    // [lw] 所有计算成功后再一次性更新余额和权益记录。
    mutableMember.pearls -= result.pearlsUsed;
    if (result.freeTimeApplied || result.pearlsUsed > 0) {
        BenefitRecord record;
        record.memberId = mutableMember.id;
        record.plate = plateResult.normalized;
        record.date = settlementDate;
        record.freeMinutes = result.freeMinutesApplied;
        record.pearlsUsed = result.pearlsUsed;
        record.pearlDiscountCents = result.pearlDiscountCents;
        benefits_.push_back(record);
    }
    return result;
}

} // namespace parking
