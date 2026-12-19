/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#ifndef PARKING_STORAGE_H
#define PARKING_STORAGE_H

#include "basic_types.h"
#include "membership.h"
#include "parking_core.h"

#include <string>
#include <vector>

namespace parking {

// [lw] 一次已完成停车的历史记录，供费用查询和报表显示。
struct ParkingRecord {
    std::string recordId;
    std::string plate;
    std::string memberId;
    TimeSeconds enterTime;
    TimeSeconds leaveTime;
    TimeSeconds parkingSeconds;
    MoneyCents baseFeeCents;
    int freeMinutesApplied;
    MoneyCents feeAfterFreeTimeCents;
    int pearlsUsed;
    MoneyCents pearlDiscountCents;
    MoneyCents finalFeeCents;
    bool memberApplied;
    CalendarDate settlementDate;

    ParkingRecord();
};

/*
 * [lw] 本地文本数据仓库。
 *
 * 控制器只通过本类保存和加载业务数据，不把含指针的栈对象直接写盘。
 */
class TextDataStore {
public:
    explicit TextDataStore(const std::string& directory);

    // [lw] 读取当前代；当前代损坏时自动回退上一代，首次运行按空数据处理。
    bool lwLoad(ParkingManager& parking,
                MembershipManager& membership,
                std::vector<ParkingRecord>& records,
                std::string* reason) const;

    // [lw] 六类文件作为一代整体提交，成功后 current 指向新代、previous 保留上一代。
    bool lwSave(const ParkingManager& parking,
                const MembershipManager& membership,
                const std::vector<ParkingRecord>& records,
                std::string* reason) const;

    const std::string& directory() const;

private:
    bool lwLoadFromDirectory(const std::string& sourceDirectory,
                             bool requireComplete,
                             ParkingManager& parking,
                             MembershipManager& membership,
                             std::vector<ParkingRecord>& records,
                             std::string* reason) const;

    std::string directory_;
};

} // namespace parking

#endif
