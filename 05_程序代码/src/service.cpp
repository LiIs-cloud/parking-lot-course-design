/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "service.h"
#include "plate_validator.h"

#include <iomanip>
#include <sstream>

namespace parking {

namespace {

struct RollbackState {
    std::vector<Vehicle> parked;
    std::vector<Vehicle> waiting;
    MembershipManager membership;
    std::vector<ParkingRecord> records;
};

RollbackState lwCaptureRollbackState(const ParkingManager& parking,
                                     const MembershipManager& membership,
                                     const std::vector<ParkingRecord>& records)
{
    // [lw] 栈对象禁止按值复制，因此用只读遍历方式导出可恢复的快照。
    RollbackState state;
    for (int i = 0; i < parking.park().size(); ++i) {
        Vehicle vehicle;
        parking.park().findFromBottom(i, &vehicle);
        state.parked.push_back(vehicle);
    }
    for (int i = 0; i < parking.waiting().size(); ++i) {
        Vehicle vehicle;
        parking.waiting().atFromFront(i, &vehicle);
        state.waiting.push_back(vehicle);
    }
    state.membership = membership;
    state.records = records;
    return state;
}

bool lwRestoreRollbackState(const RollbackState& state,
                            ParkingManager& parking,
                            MembershipManager& membership,
                            std::vector<ParkingRecord>& records,
                            std::string* reason)
{
    // [lw] 先恢复可校验的栈队列，再恢复会员和历史，保持同一业务时点。
    if (!parking.lwRestoreState(state.parked, state.waiting, reason)) {
        return false;
    }
    membership = state.membership;
    records = state.records;
    return true;
}

} // namespace

ServiceSnapshot::ServiceSnapshot()
    : capacity(0),
      now(NO_TIME),
      parked(),
      waiting(),
      members(),
      benefits(),
      records()
{
    // [lw] 默认快照为空。
}

EstimateResult::EstimateResult()
    : ok(false),
      message(),
      where(),
      plate(),
      position(0),
      enterAt(NO_TIME),
      queuedAt(NO_TIME),
      minutes(0),
      fee(),
      lastRecord(),
      hasLastRecord(false)
{
    // [lw] 默认表示车辆不在场。
}

ParkingService::ParkingService(int capacity,
                               const std::string& dataDirectory)
    : parking_(capacity),
      membership_(),
      store_(dataDirectory),
      records_()
{
#if defined(_WIN32) || defined(_WIN64)
    // [lw] 图形界面通过服务实例统一访问业务对象。
    InitializeCriticalSection(&critical_);
#endif
}

ParkingService::~ParkingService()
{
#if defined(_WIN32) || defined(_WIN64)
    // [lw] 服务销毁前释放临界区。
    DeleteCriticalSection(&critical_);
#endif
}

void ParkingService::lwLock() const
{
    // [lw] 所有业务读写都先进入同一个临界区。
#if defined(_WIN32) || defined(_WIN64)
    EnterCriticalSection(&critical_);
#endif
}

void ParkingService::lwUnlock() const
{
    // [lw] 即使分支提前返回，也由统一的RAII式调用点成对释放。
#if defined(_WIN32) || defined(_WIN64)
    LeaveCriticalSection(&critical_);
#endif
}

bool ParkingService::lwSaveLocked(std::string* reason)
{
    // [lw] 调用者已经持有锁，这里不再重复加锁。
    return store_.lwSave(parking_, membership_, records_, reason);
}

bool ParkingService::lwLoad(std::string* reason)
{
    // [lw] 启动恢复只执行一次。
    lwLock();
    const bool ok = store_.lwLoad(parking_,
                                  membership_,
                                  records_,
                                  reason);
    lwUnlock();
    return ok;
}

bool ParkingService::lwSave(std::string* reason)
{
    // [lw] 菜单“立即保存”和API修改后都使用这一入口。
    lwLock();
    const bool ok = lwSaveLocked(reason);
    lwUnlock();
    return ok;
}

std::string ParkingService::lwNextRecordIdLocked() const
{
    // [lw] 当前记录只追加不删除，使用已有数量生成唯一流水号。
    std::ostringstream stream;
    stream << 'R' << std::setw(6) << std::setfill('0')
           << (records_.size() + 1);
    return stream.str();
}

OperationResult ParkingService::lwArrive(const std::string& plate,
                                          TimeSeconds* usedTime)
{
    // [lw] 入场时间只取电脑时钟，并把本次时间返回给界面显示。
    OperationResult result;
    lwLock();
    const TimeSeconds now = lwGetSystemTimeSeconds();
    if (usedTime != NULL) {
        *usedTime = now;
    }
    if (now < 0) {
        result.code = OP_ERR_TIME;
        result.message = "failed to read system time";
        lwUnlock();
        return result;
    }
    const RollbackState before =
        lwCaptureRollbackState(parking_, membership_, records_);
    result = parking_.lwArrive(plate, now);
    if (result.ok) {
        std::string saveReason;
        if (!lwSaveLocked(&saveReason)) {
            std::string rollbackReason;
            const bool rolledBack =
                lwRestoreRollbackState(before,
                                       parking_,
                                       membership_,
                                       records_,
                                       &rollbackReason);
            result.ok = false;
            result.code = OP_ERR_INTERNAL;
            result.events.clear();
            result.message = "save failed: " + saveReason;
            result.message += rolledBack
                                  ? "; operation rolled back"
                                  : "; rollback failed: " + rollbackReason;
        }
    }
    lwUnlock();
    return result;
}

OperationResult ParkingService::lwLeave(
    const std::string& plate,
    bool useFreeTime,
    int requestedPearlUnits,
    ParkingRecord* record,
    TimeSeconds* usedTime)
{
    // [lw] 离场在一个临界区中完成会员结算、栈队列变化、历史记录和保存。
    OperationResult result;
    lwLock();
    const TimeSeconds now = lwGetSystemTimeSeconds();
    if (usedTime != NULL) {
        *usedTime = now;
    }
    CalendarDate date;
    std::string dateReason;
    if (now < 0 ||
        !lwDateFromTimestamp(now, &date, &dateReason)) {
        result.code = OP_ERR_TIME;
        result.message = "failed to read system date";
        lwUnlock();
        return result;
    }

    const RollbackState before =
        lwCaptureRollbackState(parking_, membership_, records_);
    result = parking_.lwLeaveWithMember(plate,
                                        now,
                                        date,
                                        membership_,
                                        useFreeTime,
                                        requestedPearlUnits);
    if (result.ok && result.code == OP_OK_LEFT) {
        ParkingRecord completed;
        completed.recordId = lwNextRecordIdLocked();
        completed.plate = result.removedVehicle.plate;
        completed.enterTime = result.removedVehicle.enterTime;
        completed.leaveTime = now;
        completed.parkingSeconds = now - completed.enterTime;
        completed.baseFeeCents = result.fee.feeCents;
        completed.freeMinutesApplied =
            result.memberSettlement.freeMinutesApplied;
        completed.feeAfterFreeTimeCents =
            result.memberSettlement.feeAfterFreeTime;
        completed.pearlsUsed = result.memberSettlement.pearlsUsed;
        completed.pearlDiscountCents =
            result.memberSettlement.pearlDiscountCents;
        completed.finalFeeCents =
            result.memberSettlement.finalFeeCents;
        completed.memberApplied =
            result.memberSettlement.memberApplied;
        completed.settlementDate = date;

        const Member* member =
            membership_.lwFindMemberByPlate(completed.plate);
        if (completed.memberApplied && member != NULL) {
            completed.memberId = member->id;
        }
        records_.push_back(completed);
    }

    if (result.ok) {
        std::string saveReason;
        if (!lwSaveLocked(&saveReason)) {
            std::string rollbackReason;
            const bool rolledBack =
                lwRestoreRollbackState(before,
                                       parking_,
                                       membership_,
                                       records_,
                                       &rollbackReason);
            result.ok = false;
            result.code = OP_ERR_INTERNAL;
            result.events.clear();
            result.message = "save failed: " + saveReason;
            result.message += rolledBack
                                  ? "; operation rolled back"
                                  : "; rollback failed: " + rollbackReason;
        } else if (record != NULL && result.code == OP_OK_LEFT) {
            *record = records_.back();
        }
    }
    lwUnlock();
    return result;
}

ServiceSnapshot ParkingService::lwSnapshot()
{
    // [lw] 复制最小展示数据，渲染期间不直接改动业务对象。
    ServiceSnapshot snapshot;
    lwLock();
    snapshot.capacity = parking_.capacity();
    snapshot.now = lwGetSystemTimeSeconds();
    for (int i = 0; i < parking_.park().size(); ++i) {
        Vehicle vehicle;
        parking_.park().findFromBottom(i, &vehicle);
        snapshot.parked.push_back(vehicle);
    }
    for (int i = 0; i < parking_.waiting().size(); ++i) {
        Vehicle vehicle;
        parking_.waiting().atFromFront(i, &vehicle);
        snapshot.waiting.push_back(vehicle);
    }
    snapshot.members = membership_.lwMembers();
    snapshot.benefits = membership_.lwBenefitRecords();
    snapshot.records = records_;
    lwUnlock();
    return snapshot;
}

EstimateResult ParkingService::lwEstimate(const std::string& plate)
{
    // [lw] 车主端预估不修改会员权益和星点，只读取当前状态与基础费用。
    EstimateResult result;
    PlateValidationResult plateResult = lwValidatePlateUtf8(plate);
    if (!plateResult.ok) {
        result.message = plateResult.message;
        return result;
    }
    result.plate = plateResult.normalized;

    lwLock();
    const TimeSeconds now = lwGetSystemTimeSeconds();
    if (now < 0) {
        result.message = "failed to read system time";
        lwUnlock();
        return result;
    }

    for (int i = 0; i < parking_.park().size(); ++i) {
        Vehicle vehicle;
        parking_.park().findFromBottom(i, &vehicle);
        if (vehicle.plate == result.plate) {
            result.ok = true;
            result.where = "stack";
            result.position = i + 1;
            result.enterAt = vehicle.enterTime;
            result.queuedAt = vehicle.queueTime;
            result.minutes = (now - vehicle.enterTime) / 60;
            result.fee =
                lwCalculateBaseFee(now - vehicle.enterTime, FeePolicy());
            result.message = "vehicle is parked";
            lwUnlock();
            return result;
        }
    }

    for (int i = 0; i < parking_.waiting().size(); ++i) {
        Vehicle vehicle;
        parking_.waiting().atFromFront(i, &vehicle);
        if (vehicle.plate == result.plate) {
            result.ok = true;
            result.where = "waiting";
            result.position = i + 1;
            result.queuedAt = vehicle.queueTime;
            result.minutes = (now - vehicle.queueTime) / 60;
            result.fee = lwCalculateBaseFee(0, FeePolicy());
            result.message = "vehicle is waiting";
            lwUnlock();
            return result;
        }
    }

    // [lw] 不在场时返回最近一条历史结算，供车主端确认已离场。
    for (std::size_t i = records_.size(); i > 0; --i) {
        if (records_[i - 1].plate == result.plate) {
            result.lastRecord = records_[i - 1];
            result.hasLastRecord = true;
            break;
        }
    }
    result.ok = true;
    result.where = "out";
    result.message = result.hasLastRecord
                         ? "vehicle has left"
                         : "vehicle is not present";
    lwUnlock();
    return result;
}

bool ParkingService::lwAddMember(
    const std::string& memberId,
    MemberLevel level,
    int pearls,
    const std::vector<std::string>& plates,
    std::string* reason)
{
    // [lw] 会员变更与保存作为一个加锁操作。
    lwLock();
    MembershipManager before = membership_;
    bool ok =
        membership_.lwAddMember(memberId, level, pearls, plates, reason);
    if (ok) {
        std::string saveReason;
        if (!lwSaveLocked(&saveReason)) {
            membership_ = before;
            ok = false;
            const std::string message = "save failed: " + saveReason;
            if (reason != NULL) *reason = message;
        }
    }
    lwUnlock();
    return ok;
}

bool ParkingService::lwBindPlate(const std::string& memberId,
                                 const std::string& plate,
                                 std::string* reason)
{
    // [lw] 绑定成功后立即保存。
    lwLock();
    MembershipManager before = membership_;
    bool ok = membership_.lwBindPlate(memberId, plate, reason);
    if (ok) {
        std::string saveReason;
        if (!lwSaveLocked(&saveReason)) {
            membership_ = before;
            ok = false;
            const std::string message = "save failed: " + saveReason;
            if (reason != NULL) *reason = message;
        }
    }
    lwUnlock();
    return ok;
}

bool ParkingService::lwUnbindPlate(const std::string& memberId,
                                   const std::string& plate,
                                   std::string* reason)
{
    // [lw] 解绑成功后立即保存。
    lwLock();
    MembershipManager before = membership_;
    bool ok = membership_.lwUnbindPlate(memberId, plate, reason);
    if (ok) {
        std::string saveReason;
        if (!lwSaveLocked(&saveReason)) {
            membership_ = before;
            ok = false;
            const std::string message = "save failed: " + saveReason;
            if (reason != NULL) *reason = message;
        }
    }
    lwUnlock();
    return ok;
}

bool ParkingService::lwAdjustPearls(const std::string& memberId,
                                    int delta,
                                    std::string* reason)
{
    // [lw] 余额不得为负，由MembershipManager检查。
    lwLock();
    MembershipManager before = membership_;
    bool ok = membership_.lwAdjustPearls(memberId, delta, reason);
    if (ok) {
        std::string saveReason;
        if (!lwSaveLocked(&saveReason)) {
            membership_ = before;
            ok = false;
            const std::string message = "save failed: " + saveReason;
            if (reason != NULL) *reason = message;
        }
    }
    lwUnlock();
    return ok;
}

bool ParkingService::lwFindMember(const std::string& memberId,
                                  Member* member) const
{
    // [lw] 返回会员副本，避免调用者持有锁外指针。
    lwLock();
    const Member* found = membership_.lwFindMemberById(memberId);
    const bool ok = found != NULL;
    if (ok && member != NULL) {
        *member = *found;
    }
    lwUnlock();
    return ok;
}

bool ParkingService::lwFindMemberByPlate(const std::string& plate,
                                         Member* member) const
{
    // [lw] 车主端和管理端都按绑定车牌查询同一会员账户。
    lwLock();
    const Member* found = membership_.lwFindMemberByPlate(plate);
    const bool ok = found != NULL;
    if (ok && member != NULL) {
        *member = *found;
    }
    lwUnlock();
    return ok;
}

} // namespace parking
