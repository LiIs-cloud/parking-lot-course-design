/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "storage.h"
#include "service.h"

#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#if defined(_WIN32) || defined(_WIN64)
#include <direct.h>
#endif

using namespace parking;

static int failures = 0;
static const char* LW_SU = "\xE8\x8B\x8F";

// [lw] 生成测试车牌。
static std::string lwPlate(int serial)
{
    // [lw] 使用与核心测试一致的合法普通号牌。
    std::ostringstream stream;
    stream << "A" << std::setw(5) << std::setfill('0') << serial;
    return std::string(LW_SU) + stream.str();
}

// [lw] 简单断言函数。
static void lwCheck(bool condition, const char* expression, int line)
{
    // [lw] 失败时输出行号。
    if (!condition) {
        std::cerr << "FAIL line " << line << ": "
                  << expression << std::endl;
        ++failures;
    }
}

#define LW_CHECK(expression) lwCheck((expression), #expression, __LINE__)

static void lwRemoveFile(const std::string& path)
{
    // [lw] 测试开始前删除指定文件，忽略不存在的情况。
    std::remove(path.c_str());
}

static void lwRemoveGeneration(const std::string& path)
{
    // [lw] 测试清理只处理数据仓库固定生成的目录。
    const char* names[] = {
        "config.dat", "parking.dat", "waiting.dat",
        "members.dat", "benefits.dat", "records.dat"
    };
    for (std::size_t i = 0; i < 6; ++i) {
        lwRemoveFile(path + "\\" + names[i]);
    }
#if defined(_WIN32) || defined(_WIN64)
    _rmdir(path.c_str());
#endif
}

static void lwCleanTestDirectory(const std::string& directory)
{
    // [lw] 清理正式、备份和临时文件，使每次测试从空目录开始。
    const char* names[] = {
        "config.dat", "parking.dat", "waiting.dat",
        "members.dat", "benefits.dat", "records.dat"
    };
    for (std::size_t i = 0; i < 6; ++i) {
        const std::string base = directory + "\\" + names[i];
        lwRemoveFile(base);
        lwRemoveFile(base + ".bak");
        lwRemoveFile(base + ".tmp");
    }
    lwRemoveGeneration(directory + "\\current");
    lwRemoveGeneration(directory + "\\previous");
    lwRemoveGeneration(directory + "\\transaction");
}

static void testRoundTrip(const std::string& directory)
{
    lwCleanTestDirectory(directory);

    const std::string p1 = lwPlate(1);
    const std::string p2 = lwPlate(2);
    const std::string p3 = lwPlate(3);
    ParkingManager parking(2);
    LW_CHECK(parking.lwArrive(p1, 1000).ok);
    LW_CHECK(parking.lwArrive(p2, 1100).ok);
    LW_CHECK(parking.lwArrive(p3, 1200).ok);

    std::vector<std::string> plates;
    plates.push_back(p1);
    MembershipManager membership;
    std::string reason;
    LW_CHECK(membership.lwAddMember("M1",
                                    LEVEL_V3,
                                    35,
                                    plates,
                                    &reason));

    // [lw] p1停车180分钟并使用V3免费120分钟，余下60分钟收费4元。
    const TimeSeconds leaveTime = 1000 + 180 * 60;
    OperationResult leave =
        parking.lwLeaveWithMember(p1,
                                  leaveTime,
                                  CalendarDate(2026, 12, 18),
                                  membership,
                                  true,
                                  0);
    LW_CHECK(leave.ok);
    LW_CHECK(leave.memberSettlement.finalFeeCents == 400);

    std::vector<ParkingRecord> records;
    ParkingRecord record;
    record.recordId = "R000001";
    record.plate = p1;
    record.memberId = "M1";
    record.enterTime = leave.removedVehicle.enterTime;
    record.leaveTime = leaveTime;
    record.parkingSeconds = leaveTime - record.enterTime;
    record.baseFeeCents = leave.fee.feeCents;
    record.freeMinutesApplied =
        leave.memberSettlement.freeMinutesApplied;
    record.feeAfterFreeTimeCents =
        leave.memberSettlement.feeAfterFreeTime;
    record.pearlsUsed = leave.memberSettlement.pearlsUsed;
    record.pearlDiscountCents =
        leave.memberSettlement.pearlDiscountCents;
    record.finalFeeCents = leave.memberSettlement.finalFeeCents;
    record.memberApplied = leave.memberSettlement.memberApplied;
    record.settlementDate = CalendarDate(2026, 12, 18);
    records.push_back(record);

    TextDataStore store(directory);
    LW_CHECK(store.lwSave(parking, membership, records, &reason));

    // [lw] 新建对象模拟程序重启，再完整加载全部状态。
    ParkingManager restoredParking(2);
    MembershipManager restoredMembership;
    std::vector<ParkingRecord> restoredRecords;
    LW_CHECK(store.lwLoad(restoredParking,
                          restoredMembership,
                          restoredRecords,
                          &reason));

    LW_CHECK(restoredParking.park().size() == 2);
    LW_CHECK(restoredParking.waiting().empty());
    Vehicle first;
    Vehicle second;
    LW_CHECK(restoredParking.park().findFromBottom(0, &first));
    LW_CHECK(restoredParking.park().findFromBottom(1, &second));
    LW_CHECK(first.plate == p2);
    LW_CHECK(first.enterTime == 1100);
    LW_CHECK(second.plate == p3);
    LW_CHECK(second.enterTime == leaveTime);
    LW_CHECK(second.queueTime == 1200);

    const Member* member =
        restoredMembership.lwFindMemberById("M1");
    LW_CHECK(member != NULL);
    LW_CHECK(member->level == LEVEL_V3);
    LW_CHECK(member->pearls == 35);
    LW_CHECK(member->boundPlates.size() == 1);
    LW_CHECK(member->boundPlates[0] == p1);
    LW_CHECK(restoredMembership.lwBenefitRecords().size() == 1);
    LW_CHECK(restoredRecords.size() == 1);
    LW_CHECK(restoredRecords[0].recordId == "R000001");
    LW_CHECK(restoredRecords[0].finalFeeCents == 400);

    // [lw] 第二次保存成功后，current为最新代，previous保留第一代。
    LW_CHECK(restoredMembership.lwAdjustPearls("M1", 5, &reason));
    LW_CHECK(store.lwSave(restoredParking,
                          restoredMembership,
                          restoredRecords,
                          &reason));
    TextDataStore previousStore(directory + "\\previous");
    ParkingManager backupParking(2);
    MembershipManager backupMembership;
    std::vector<ParkingRecord> backupRecords;
    LW_CHECK(previousStore.lwLoad(backupParking,
                                  backupMembership,
                                  backupRecords,
                                  &reason));
    const Member* backupMember =
        backupMembership.lwFindMemberById("M1");
    LW_CHECK(backupMember != NULL);
    LW_CHECK(backupMember != NULL && backupMember->pearls == 35);
    LW_CHECK(backupParking.park().size() == 2);

    // [lw] 故障注入：transaction 被普通文件占用时，新保存失败且 current 不变。
    LW_CHECK(restoredMembership.lwAdjustPearls("M1", 1, &reason));
    {
        std::ofstream blocker(
            (directory + "\\transaction").c_str(),
            std::ios::out | std::ios::binary | std::ios::trunc);
        blocker << "not a directory\n";
    }
    LW_CHECK(!store.lwSave(restoredParking,
                           restoredMembership,
                           restoredRecords,
                           &reason));
    lwRemoveFile(directory + "\\transaction");
    ParkingManager unchangedParking(2);
    MembershipManager unchangedMembership;
    std::vector<ParkingRecord> unchangedRecords;
    LW_CHECK(store.lwLoad(unchangedParking,
                          unchangedMembership,
                          unchangedRecords,
                          &reason));
    const Member* unchangedMember =
        unchangedMembership.lwFindMemberById("M1");
    LW_CHECK(unchangedMember != NULL);
    LW_CHECK(unchangedMember != NULL && unchangedMember->pearls == 40);

    // [lw] 故障注入：破坏 current 后，启动加载必须自动回退完整 previous。
    {
        std::ofstream corrupt(
            (directory + "\\current\\parking.dat").c_str(),
            std::ios::out | std::ios::binary | std::ios::trunc);
        corrupt << "broken-data\n";
    }
    ParkingManager fallbackParking(2);
    MembershipManager fallbackMembership;
    std::vector<ParkingRecord> fallbackRecords;
    LW_CHECK(store.lwLoad(fallbackParking,
                          fallbackMembership,
                          fallbackRecords,
                          &reason));
    const Member* fallbackMember =
        fallbackMembership.lwFindMemberById("M1");
    LW_CHECK(fallbackMember != NULL);
    LW_CHECK(fallbackMember != NULL && fallbackMember->pearls == 35);
    LW_CHECK(fallbackParking.park().size() == 2);
}

static void testServiceRollback(const std::string& directory)
{
    // [lw] 故障注入：把数据目录路径占成普通文件，强制每次保存失败。
    const std::string blocked = directory + "_blocked_by_file";
    lwRemoveFile(blocked);
    {
        std::ofstream blocker(blocked.c_str(),
                              std::ios::out | std::ios::binary | std::ios::trunc);
        blocker << "not a directory\n";
    }

    {
        ParkingService service(2, blocked);
        TimeSeconds usedTime = NO_TIME;
        const OperationResult result =
            service.lwArrive(lwPlate(9), &usedTime);
        LW_CHECK(!result.ok);
        LW_CHECK(result.code == OP_ERR_INTERNAL);
        LW_CHECK(result.message.find("rolled back") != std::string::npos);
        const ServiceSnapshot snapshot = service.lwSnapshot();
        LW_CHECK(snapshot.parked.empty());
        LW_CHECK(snapshot.waiting.empty());
    }
    lwRemoveFile(blocked);
}

static void testFirstRunWithoutFiles(const std::string& directory)
{
    // [lw] 数据目录不存在时，加载应视为首次运行而不是错误。
    ParkingManager parking(2);
    MembershipManager membership;
    std::vector<ParkingRecord> records;
    std::string reason;
    TextDataStore emptyStore(directory + "_does_not_exist");
    LW_CHECK(emptyStore.lwLoad(parking, membership, records, &reason));
    LW_CHECK(parking.park().empty());
    LW_CHECK(parking.waiting().empty());
    LW_CHECK(membership.lwMembers().empty());
    LW_CHECK(records.empty());
}

int main(int argc, char* argv[])
{
    const std::string directory =
        argc >= 2 ? argv[1] : "work\\storage_test";
    // [lw] 验证完整保存恢复、备份生成和首次空运行。
    testRoundTrip(directory);
    testServiceRollback(directory);
    testFirstRunWithoutFiles(directory);

    if (failures != 0) {
        std::cerr << failures << " check(s) failed." << std::endl;
        return 1;
    }

    std::cout << "All storage tests passed." << std::endl;
    return 0;
}
