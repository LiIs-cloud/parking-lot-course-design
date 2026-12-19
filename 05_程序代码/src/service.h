/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#ifndef PARKING_SERVICE_H
#define PARKING_SERVICE_H

#include "clock.h"
#include "membership.h"
#include "parking_core.h"
#include "storage.h"

#if defined(_WIN32) || defined(_WIN64)
#include <windows.h>
#endif

#include <string>
#include <vector>

namespace parking {

// [lw] 给图形界面读取的统一状态副本。
struct ServiceSnapshot {
    int capacity;
    TimeSeconds now;
    std::vector<Vehicle> parked;
    std::vector<Vehicle> waiting;
    std::vector<Member> members;
    std::vector<BenefitRecord> benefits;
    std::vector<ParkingRecord> records;

    ServiceSnapshot();
};

// [lw] 车主端费用预估结果。
struct EstimateResult {
    bool ok;
    std::string message;
    std::string where; // stack / waiting / out
    std::string plate;
    int position;
    TimeSeconds enterAt;
    TimeSeconds queuedAt;
    TimeSeconds minutes;
    FeeBreakdown fee;
    ParkingRecord lastRecord;
    bool hasLastRecord;

    EstimateResult();
};

/*
 * [lw] 图形界面应用服务层。
 *
 * 界面只通过本类读写业务对象；所有修改集中在服务层完成，
 * 避免窗口消息、动画刷新和业务状态直接交叉。
 */
class ParkingService {
public:
    ParkingService(int capacity, const std::string& dataDirectory);
    ~ParkingService();

    bool lwLoad(std::string* reason);
    bool lwSave(std::string* reason);

    OperationResult lwArrive(const std::string& plate,
                             TimeSeconds* usedTime = NULL);

    OperationResult lwLeave(const std::string& plate,
                            bool useFreeTime,
                            int requestedPearlUnits,
                            ParkingRecord* record = NULL,
                            TimeSeconds* usedTime = NULL);

    ServiceSnapshot lwSnapshot();
    EstimateResult lwEstimate(const std::string& plate);

    bool lwAddMember(const std::string& memberId,
                     MemberLevel level,
                     int pearls,
                     const std::vector<std::string>& plates,
                     std::string* reason);
    bool lwBindPlate(const std::string& memberId,
                     const std::string& plate,
                     std::string* reason);
    bool lwUnbindPlate(const std::string& memberId,
                       const std::string& plate,
                       std::string* reason);
    bool lwAdjustPearls(const std::string& memberId,
                        int delta,
                        std::string* reason);
    bool lwFindMember(const std::string& memberId, Member* member) const;
    bool lwFindMemberByPlate(const std::string& plate, Member* member) const;

private:
    ParkingService(const ParkingService&);
    ParkingService& operator=(const ParkingService&);

    void lwLock() const;
    void lwUnlock() const;
    bool lwSaveLocked(std::string* reason);
    std::string lwNextRecordIdLocked() const;

    ParkingManager parking_;
    MembershipManager membership_;
    TextDataStore store_;
    std::vector<ParkingRecord> records_;

#if defined(_WIN32) || defined(_WIN64)
    mutable CRITICAL_SECTION critical_;
#endif
};

} // namespace parking

#endif
