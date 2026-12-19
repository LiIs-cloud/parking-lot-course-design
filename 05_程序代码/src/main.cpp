/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "clock.h"
#include "instance_lock.h"
#include "membership.h"
#include "parking_core.h"
#include "plate_validator.h"
#include "storage.h"
#include "visualizer.h"

#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

using namespace parking;

// [lw] 清空错误输入后的整行缓冲区。
static void lwDiscardLine()
{
    // [lw] 最多忽略到换行，防止残留字符影响下一次读取。
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
}

// [lw] 读取限定范围的整数；遇到EOF时返回false，让程序正常退出。
static bool lwReadInt(const std::string& prompt, int minimum,
                      int maximum, int* value)
{
    // [lw] 非法输入只重新提问，不把错误值交给业务模块。
    while (true) {
        std::cout << prompt;
        int input = 0;
        if (!(std::cin >> input)) {
            if (std::cin.eof()) {
                return false;
            }
            std::cout << "输入不是整数，请重试。" << std::endl;
            std::cin.clear();
            lwDiscardLine();
            continue;
        }
        lwDiscardLine();
        if (input < minimum || input > maximum) {
            std::cout << "输入超出范围 [" << minimum
                      << ", " << maximum << "]。" << std::endl;
            continue;
        }
        *value = input;
        return true;
    }
}

// [lw] 读取一个不含空白的非空字符串。
static bool lwReadText(const std::string& prompt, std::string* value)
{
    // [lw] 会员编号和车牌都不允许内部空白。
    while (true) {
        std::cout << prompt;
        std::string input;
        if (!(std::cin >> input)) {
            return false;
        }
        lwDiscardLine();
        if (!input.empty()) {
            *value = input;
            return true;
        }
        std::cout << "输入不能为空。" << std::endl;
    }
}

// [lw] 把时间戳转换为界面时间，未赋值时显示短横线。
static std::string lwShowTime(TimeSeconds timestamp)
{
    // [lw] 便道车辆没有正式入场时间时使用 '-'。
    if (timestamp < 0) {
        return "-";
    }
    LocalDateTime value;
    std::string reason;
    if (!lwConvertToLocalDateTime(timestamp, &value, &reason)) {
        return "(时间无效)";
    }
    return lwFormatLocalDateTime(value);
}

// [lw] 把操作结果编码转换为中文提示。
static std::string lwOperationText(const OperationResult& result)
{
    // [lw] 界面显示稳定中文，详细英文消息保留在result.message供调试。
    switch (result.code) {
    case OP_OK_PARKED:
        return "车辆已进入停车场。";
    case OP_OK_WAITED:
        return "停车场已满，车辆已进入便道等待。";
    case OP_OK_LEFT:
        return "车辆离场完成。";
    case OP_OK_CANCELLED_WAIT:
        return "便道车辆已取消排队，不收费。";
    case OP_ERR_INPUT:
        return "输入或车牌格式错误。";
    case OP_ERR_DUPLICATE:
        return "该车牌已在停车场或便道中。";
    case OP_ERR_FULL:
        return "停车场和便道均已满。";
    case OP_ERR_NOT_FOUND:
        return "没有找到该车辆。";
    case OP_ERR_TIME:
        return "离场时间早于入场时间。";
    case OP_ERR_FEE:
        return "费用计算失败。";
    default:
        return "内部状态错误。";
    }
}

// [lw] 保存全部业务数据，失败时提示具体原因。
static bool lwSaveAll(const TextDataStore& store,
                      const ParkingManager& parking,
                      const MembershipManager& membership,
                      const std::vector<ParkingRecord>& records)
{
    // [lw] 每次成功修改后都尝试保存，确保重启可以恢复。
    std::string reason;
    if (!store.lwSave(parking, membership, records, &reason)) {
        std::cout << "保存失败：" << reason << std::endl;
        return false;
    }
    return true;
}

struct ConsoleRollbackState {
    std::vector<Vehicle> parked;
    std::vector<Vehicle> waiting;
    MembershipManager membership;
    std::vector<ParkingRecord> records;
};

static ConsoleRollbackState lwCaptureConsoleState(
    const ParkingManager& parking,
    const MembershipManager& membership,
    const std::vector<ParkingRecord>& records)
{
    // [lw] 核心栈不可按值复制，用导出数据保存回滚前状态。
    ConsoleRollbackState state;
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

static void lwRestoreConsoleState(const ConsoleRollbackState& state,
                                  ParkingManager& parking,
                                  MembershipManager& membership,
                                  std::vector<ParkingRecord>& records,
                                  const char* operation)
{
    // [lw] 保存失败时恢复操作前快照，并向用户明确说明已回滚。
    std::string reason;
    if (!parking.lwRestoreState(state.parked, state.waiting, &reason)) {
        std::cout << operation << "回滚失败：" << reason << std::endl;
        return;
    }
    membership = state.membership;
    records = state.records;
    std::cout << "磁盘保存失败，" << operation << "已回滚，内存状态未改变。"
              << std::endl;
}

// [lw] 暂停在可视化画面，让用户按回车后再回到菜单。
static void lwPause()
{
    // [lw] 菜单读取已经清掉当前行，这里等待下一行回车。
    std::cout << "\n按回车返回菜单...";
    std::cin.get();
}

// [lw] 用可视化控制台显示停车场、便道和临时让路区。
static void lwShowParkingStatus(const ParkingManager& parking)
{
    // [lw] 实时读取管理器状态并渲染整帧，不修改业务数据。
    TimeSeconds now = lwGetSystemTimeSeconds();
    if (now < 0) {
        now = 0;
    }
    lwRenderParking(parking, now, "查看当前停车场状态");
    lwPause();
}

// [lw] 显示历史停车记录。
static void lwShowHistory(const std::vector<ParkingRecord>& records)
{
    // [lw] 历史记录只读显示，不在菜单中直接修改。
    std::cout << "\n历史停车记录，共 " << records.size() << " 条。"
              << std::endl;
    if (records.empty()) {
        return;
    }
    for (std::size_t i = 0; i < records.size(); ++i) {
        const ParkingRecord& record = records[i];
        std::cout << record.recordId << " | " << record.plate
                  << " | 入场 " << lwShowTime(record.enterTime)
                  << " | 离场 " << lwShowTime(record.leaveTime)
                  << " | 基础 " << lwFormatYuan(record.baseFeeCents)
                  << "元 | 免费 " << record.freeMinutesApplied << "分钟"
                  << " | 星点 " << record.pearlsUsed
                  << " | 实付 " << lwFormatYuan(record.finalFeeCents)
                  << "元" << std::endl;
    }
}

// [lw] 打印单个会员的账户信息。
static void lwShowMember(const Member& member)
{
    // [lw] 等级编号与项目V1-V5一一对应。
    std::cout << "会员：" << member.id
              << " | 等级：V" << static_cast<int>(member.level)
              << " | 星点：" << member.pearls
              << " | 状态：" << static_cast<int>(member.status)
              << " | 绑定车牌：";
    if (member.boundPlates.empty()) {
        std::cout << "（无）";
    } else {
        for (std::size_t i = 0; i < member.boundPlates.size(); ++i) {
            if (i > 0) {
                std::cout << "，";
            }
            std::cout << member.boundPlates[i];
        }
    }
    std::cout << std::endl;
}

// [lw] 会员管理子菜单。
static void lwMemberMenu(const TextDataStore& store,
                         const ParkingManager& parking,
                         MembershipManager& membership,
                         const std::vector<ParkingRecord>& records)
{
    while (true) {
        std::cout << "\n=== 会员管理 ===" << std::endl
                  << "1. 新增会员" << std::endl
                  << "2. 绑定车牌" << std::endl
                  << "3. 解绑车牌" << std::endl
                  << "4. 调整星点余额" << std::endl
                  << "5. 查询会员" << std::endl
                  << "0. 返回主菜单" << std::endl;
        int choice = 0;
        if (!lwReadInt("请选择：", 0, 5, &choice)) {
            return;
        }
        if (choice == 0) {
            return;
        }

        std::string reason;
        if (choice == 1) {
            std::string id;
            if (!lwReadText("会员编号（不含空格和竖线）：", &id)) {
                return;
            }
            int level = 0;
            int pearls = 0;
            int count = 0;
            if (!lwReadInt("等级（1-5，对应V1-V5）：", 1, 5, &level) ||
                !lwReadInt("初始星点（0-100000000）：", 0, 100000000, &pearls) ||
                !lwReadInt("初始绑定车牌数量（0-6）：", 0, 6, &count)) {
                return;
            }
            std::vector<std::string> plates;
            for (int i = 0; i < count; ++i) {
                std::string plate;
                std::ostringstream prompt;
                prompt << "第" << (i + 1) << "个绑定车牌：";
                if (!lwReadText(prompt.str(), &plate)) {
                    return;
                }
                plates.push_back(plate);
            }
            MembershipManager before = membership;
            if (membership.lwAddMember(
                    id,
                    static_cast<MemberLevel>(level),
                    pearls,
                    plates,
                    &reason)) {
                if (lwSaveAll(store, parking, membership, records)) {
                    std::cout << "会员新增成功。" << std::endl;
                } else {
                    membership = before;
                    std::cout << "会员新增已回滚。" << std::endl;
                }
            } else {
                std::cout << "会员新增失败：" << reason << std::endl;
            }
        } else if (choice == 2 || choice == 3) {
            std::string id;
            std::string plate;
            if (!lwReadText("会员编号：", &id) ||
                !lwReadText("车牌：", &plate)) {
                return;
            }
            MembershipManager before = membership;
            const bool success =
                choice == 2
                    ? membership.lwBindPlate(id, plate, &reason)
                    : membership.lwUnbindPlate(id, plate, &reason);
            if (success) {
                if (lwSaveAll(store, parking, membership, records)) {
                    std::cout << (choice == 2 ? "绑定成功。" : "解绑成功。")
                              << std::endl;
                } else {
                    membership = before;
                    std::cout << "车牌关系修改已回滚。" << std::endl;
                }
            } else {
                std::cout << "操作失败：" << reason << std::endl;
            }
        } else if (choice == 4) {
            std::string id;
            int delta = 0;
            if (!lwReadText("会员编号：", &id) ||
                !lwReadInt("星点变化量（可负，范围-100000000到100000000）：",
                           -100000000,
                           100000000,
                           &delta)) {
                return;
            }
            MembershipManager before = membership;
            if (membership.lwAdjustPearls(id, delta, &reason)) {
                if (lwSaveAll(store, parking, membership, records)) {
                    std::cout << "星点余额调整成功。" << std::endl;
                } else {
                    membership = before;
                    std::cout << "星点余额调整已回滚。" << std::endl;
                }
            } else {
                std::cout << "调整失败：" << reason << std::endl;
            }
        } else if (choice == 5) {
            std::string id;
            if (!lwReadText("会员编号：", &id)) {
                return;
            }
            const Member* member = membership.lwFindMemberById(id);
            if (member == NULL) {
                std::cout << "会员不存在。" << std::endl;
            } else {
                lwShowMember(*member);
            }
        }
    }
}

// [lw] 处理车辆入场。
static void lwHandleArrival(const TextDataStore& store,
                            ParkingManager& parking,
                            MembershipManager& membership,
                            std::vector<ParkingRecord>& records)
{
    // [lw] 时间只从电脑读取，车牌格式由核心统一校验。
    std::string plate;
    if (!lwReadText("请输入车牌：", &plate)) {
        return;
    }
    const TimeSeconds now = lwGetSystemTimeSeconds();
    if (now < 0) {
        std::cout << "读取电脑时间失败。" << std::endl;
        return;
    }
    const ConsoleRollbackState rollback =
        lwCaptureConsoleState(parking, membership, records);
    const VisualState before = lwCaptureVisualState(parking);
    OperationResult result = parking.lwArrive(plate, now);
    if (!result.ok) {
        std::cout << lwOperationText(result) << " 原因：" << result.message
                  << std::endl;
        return;
    }
    if (!lwSaveAll(store, parking, membership, records)) {
        lwRestoreConsoleState(rollback,
                              parking,
                              membership,
                              records,
                              "入场");
        return;
    }
    lwAnimateOperation(before, result, now);
    lwPause();
}

// [lw] 处理车辆离场和会员结算。
static void lwHandleDeparture(const TextDataStore& store,
                              ParkingManager& parking,
                              MembershipManager& membership,
                              std::vector<ParkingRecord>& records)
{
    // [lw] 离场前读取电脑时间和结算自然日。
    std::string plate;
    if (!lwReadText("请输入离场车牌：", &plate)) {
        return;
    }
    const TimeSeconds now = lwGetSystemTimeSeconds();
    CalendarDate settlementDate;
    std::string reason;
    if (now < 0 ||
        !lwDateFromTimestamp(now, &settlementDate, &reason)) {
        std::cout << "读取电脑日期失败。" << std::endl;
        return;
    }

    const Member* memberBefore = membership.lwFindMemberByPlate(plate);
    bool useFreeTime = false;
    int pearlUnits = 0;
    if (memberBefore != NULL) {
        std::cout << "识别到绑定会员：V"
                  << static_cast<int>(memberBefore->level)
                  << "，星点余额 " << memberBefore->pearls
                  << "，当前免费时长 "
                  << lwFreeMinutesForLevel(memberBefore->level)
                  << " 分钟。" << std::endl;
        int choice = 0;
        if (!lwReadInt("是否使用会员免费时长（1是，0否）：",
                       0, 1, &choice)) {
            return;
        }
        useFreeTime = choice == 1;
        const int maxUnits =
            memberBefore->pearls / 10 > 10000000
                ? 10000000
                : memberBefore->pearls / 10;
        if (!lwReadInt("希望用星点抵扣多少元（每1元消耗10星点）：",
                       0, maxUnits, &pearlUnits)) {
            return;
        }
        memberBefore = NULL;
    }

    const ConsoleRollbackState rollback =
        lwCaptureConsoleState(parking, membership, records);
    const VisualState before = lwCaptureVisualState(parking);
    OperationResult result = parking.lwLeaveWithMember(
        plate,
        now,
        settlementDate,
        membership,
        useFreeTime,
        pearlUnits);
    if (!result.ok) {
        std::cout << lwOperationText(result) << " " << result.message
                  << std::endl;
        return;
    }

    if (result.code == OP_OK_CANCELLED_WAIT) {
        if (!lwSaveAll(store, parking, membership, records)) {
            lwRestoreConsoleState(rollback,
                                  parking,
                                  membership,
                                  records,
                                  "便道取消");
            return;
        }
        lwAnimateOperation(before, result, now);
        lwPause();
        return;
    }

    const Member* memberAfter =
        membership.lwFindMemberByPlate(plate);
    std::string memberId;
    if (result.memberSettlement.memberApplied && memberAfter != NULL) {
        memberId = memberAfter->id;
    }
    ParkingRecord record;
    std::ostringstream idStream;
    idStream << 'R' << std::setw(6) << std::setfill('0')
             << (records.size() + 1);
    record.recordId = idStream.str();
    record.plate = result.removedVehicle.plate;
    record.memberId = memberId;
    record.enterTime = result.removedVehicle.enterTime;
    record.leaveTime = now;
    record.parkingSeconds = now - record.enterTime;
    record.baseFeeCents = result.fee.feeCents;
    record.freeMinutesApplied =
        result.memberSettlement.freeMinutesApplied;
    record.feeAfterFreeTimeCents =
        result.memberSettlement.feeAfterFreeTime;
    record.pearlsUsed = result.memberSettlement.pearlsUsed;
    record.pearlDiscountCents =
        result.memberSettlement.pearlDiscountCents;
    record.finalFeeCents = result.memberSettlement.finalFeeCents;
    record.memberApplied = result.memberSettlement.memberApplied;
    record.settlementDate = settlementDate;
    records.push_back(record);

    if (!lwSaveAll(store, parking, membership, records)) {
        lwRestoreConsoleState(rollback,
                              parking,
                              membership,
                              records,
                              "离场结算");
        return;
    }

    lwAnimateOperation(before, result, now);

    // [lw] 动画结束停留最终状态，并把本次收费结果写在画面底部。
    std::ostringstream summary;
    summary << record.plate << " 离场结算：实付 "
            << lwFormatYuan(record.finalFeeCents) << " 元";
    if (record.memberApplied) {
        summary << "，会员免费 " << record.freeMinutesApplied
                << " 分钟，抵扣星点 " << record.pearlsUsed;
    }
    lwRenderParking(parking, now, summary.str());
    lwPause();
}

int main(int argc, char* argv[])
{
    /*
     * [lw] 原创代码标识
     * 作者：lw（GitHub：LiIs-cloud）
     * 文件：停车场管理系统控制台主入口 main.cpp
     *
     * 本文件及同仓库业务代码由 lw 原创实现，公开仅供学习、研究和开源阅读参考。
     * 请勿删除署名或整份复制后作为本人成果、竞赛或商业成果提交。
     */
#if defined(_WIN32) || defined(_WIN64)
    // [lw] 控制台切到UTF-8，保证源码中的中文提示和车牌可读。
    std::system("chcp 65001 > nul");
#endif
    std::cout
        << "\n[原创代码标识] 作者：lw | GitHub：LiIs-cloud\n"
        << "本项目公开仅供学习与开源参考，请勿删除署名或整份复制提交。\n"
        << std::endl;
    std::string dataDirectory = "data";
    if (argc >= 2) {
        dataDirectory = argv[1];
    }
    DataDirectoryLock instanceLock(dataDirectory);
    if (!instanceLock.lwAcquired()) {
        std::cout << "该数据目录正被另一个程序实例使用，请先关闭已有窗口。"
                  << std::endl;
        return 1;
    }
    TextDataStore store(dataDirectory);

    int capacity = 0;
    if (!lwReadInt("请输入停车场容量（1-100）：", 1, 100, &capacity)) {
        return 0;
    }

    ParkingManager parking(capacity);
    MembershipManager membership;
    std::vector<ParkingRecord> records;
    std::string loadReason;
    if (!store.lwLoad(parking, membership, records, &loadReason)) {
        std::cout << "加载数据失败：" << loadReason << std::endl;
        return 1;
    }

    std::cout << "\n停车场管理系统（作者：lw）" << std::endl
              << "数据目录：" << store.directory() << std::endl;
    if (!parking.park().empty() || !parking.waiting().empty()) {
        std::cout << "已恢复上次保存的场内车辆和便道队列。" << std::endl;
    }

    while (true) {
        std::cout << "\n=== 主菜单 ===" << std::endl
                  << "1. 车辆入场" << std::endl
                  << "2. 车辆离场/便道取消" << std::endl
                  << "3. 查看可视化停车场" << std::endl
                  << "4. 查询历史记录" << std::endl
                  << "5. 会员管理" << std::endl
                  << "6. 立即保存" << std::endl
                  << "0. 保存并退出" << std::endl;
        int choice = -1;
        if (!lwReadInt("请选择：", 0, 6, &choice)) {
            lwSaveAll(store, parking, membership, records);
            return 0;
        }
        if (choice == 0) {
            if (lwSaveAll(store, parking, membership, records)) {
                std::cout << "数据已保存，程序结束。" << std::endl;
            }
            return 0;
        } else if (choice == 1) {
            lwHandleArrival(store, parking, membership, records);
        } else if (choice == 2) {
            lwHandleDeparture(store, parking, membership, records);
        } else if (choice == 3) {
            lwShowParkingStatus(parking);
        } else if (choice == 4) {
            lwShowHistory(records);
        } else if (choice == 5) {
            lwMemberMenu(store, parking, membership, records);
        } else if (choice == 6) {
            if (lwSaveAll(store, parking, membership, records)) {
                std::cout << "保存成功。" << std::endl;
            }
        }
    }
}
