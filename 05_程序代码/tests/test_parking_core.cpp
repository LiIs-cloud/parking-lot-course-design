/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "parking_core.h"

#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

using namespace parking;

static int failures = 0;

// [lw] 使用 UTF-8 字节表示“苏”，避免窄字符串受源文件编码影响。
static const char* LW_SU = "\xE8\x8B\x8F";

// [lw] 生成合法的普通民用测试车牌：苏A00001、苏A00002 ...
static std::string lwPlate(int serial)
{
    // [lw] 五位序号不足部分补0，保证每个测试车牌都满足7字符规则。
    std::ostringstream stream;
    stream << "A" << std::setw(5) << std::setfill('0') << serial;
    return std::string(LW_SU) + stream.str();
}

// [lw] 不依赖第三方测试框架，失败时打印表达式所在的源码行号。
static void check(bool condition, const char* expression, int line)
{
    // [lw] 统一断言入口，避免测试依赖额外框架。
    if (!condition) {
        std::cerr << "FAIL line " << line << ": "
                  << expression << std::endl;
        ++failures;
    }
}

#define CHECK(expression) check((expression), #expression, __LINE__)

static void expectStackOrder(const SeqStack& stack,
                             const std::string* expected,
                             int expectedCount)
{
    // [lw] 从栈底到栈顶逐个核对车牌，防止漏掉顺序错误。
    CHECK(stack.size() == expectedCount);
    for (int i = 0; i < expectedCount; ++i) {
        Vehicle vehicle;
        CHECK(stack.findFromBottom(i, &vehicle));
        CHECK(vehicle.plate == expected[i]);
    }
}

static void expectQueueOrder(const WaitingQueue& queue,
                             const std::string* expected,
                             int expectedCount)
{
    // [lw] 按队头到队尾的逻辑顺序核对。
    CHECK(queue.size() == expectedCount);
    for (int i = 0; i < expectedCount; ++i) {
        Vehicle vehicle;
        CHECK(queue.atFromFront(i, &vehicle));
        CHECK(vehicle.plate == expected[i]);
    }
}

static void testBlockingVehicleAndPromotion()
{
    /*
     * [lw] 容量为2，p1、p2在场内，p3在便道。
     * p1离场时必须先让p2进入辅助栈，再恢复p2，最后让p3补位。
     */
    const std::string p1 = lwPlate(1);
    const std::string p2 = lwPlate(2);
    const std::string p3 = lwPlate(3);
    ParkingManager manager(2);

    OperationResult first = manager.lwArrive(p1, 100);
    OperationResult second = manager.lwArrive(p2, 110);
    OperationResult third = manager.lwArrive(p3, 120);

    CHECK(first.code == OP_OK_PARKED);
    CHECK(second.code == OP_OK_PARKED);
    CHECK(third.code == OP_OK_WAITED);
    CHECK(manager.waiting().size() == 1);

    OperationResult leave = manager.lwLeave(p1, 200);
    CHECK(leave.ok);
    CHECK(leave.code == OP_OK_LEFT);
    CHECK(leave.removedVehicle.plate == p1);
    CHECK(leave.events.size() == 4);
    CHECK(leave.events[0].type == EVENT_MOVE_TO_TEMP);
    CHECK(leave.events[0].plate == p2);
    CHECK(leave.events[1].type == EVENT_LEAVE_PARK);
    CHECK(leave.events[2].type == EVENT_RESTORE_FROM_TEMP);
    CHECK(leave.events[2].plate == p2);
    CHECK(leave.events[3].type == EVENT_PROMOTE_TO_PARK);
    CHECK(leave.events[3].plate == p3);

    const std::string expectedPark[] = {p2, p3};
    expectStackOrder(manager.park(), expectedPark, 2);
    expectQueueOrder(manager.waiting(), NULL, 0);

    Vehicle promoted;
    CHECK(manager.park().findFromBottom(1, &promoted));
    // [lw] p3的排队时间保持120，但计费起点更新为补位时刻200。
    CHECK(promoted.queueTime == 120);
    CHECK(promoted.enterTime == 200);

    std::string reason;
    CHECK(manager.lwValidateState(&reason));
}

static void testDeepStackRestoration()
{
    // [lw] 四个连续入场的车辆中移走p2，验证其余车辆恢复为p1、p3、p4。
    const std::string p1 = lwPlate(1);
    const std::string p2 = lwPlate(2);
    const std::string p3 = lwPlate(3);
    const std::string p4 = lwPlate(4);
    ParkingManager manager(4);
    manager.lwArrive(p1, 10);
    manager.lwArrive(p2, 20);
    manager.lwArrive(p3, 30);
    manager.lwArrive(p4, 40);

    OperationResult result = manager.lwLeave(p2, 50);
    CHECK(result.ok);
    CHECK(result.events.size() == 5);

    const std::string expected[] = {p1, p3, p4};
    expectStackOrder(manager.park(), expected, 3);
    CHECK(manager.temporaryStack().empty());
}

static void testQueueCancelAndFifo()
{
    // [lw] 便道p2、p3、p4中取消p3，队列应变为p2、p4，p2仍先补位。
    const std::string p1 = lwPlate(1);
    const std::string p2 = lwPlate(2);
    const std::string p3 = lwPlate(3);
    const std::string p4 = lwPlate(4);
    const std::string p5 = lwPlate(5);
    ParkingManager manager(1);
    manager.lwArrive(p1, 1);
    manager.lwArrive(p2, 2);
    manager.lwArrive(p3, 3);
    manager.lwArrive(p4, 4);

    OperationResult cancel = manager.lwLeave(p3, 5);
    CHECK(cancel.ok);
    CHECK(cancel.code == OP_OK_CANCELLED_WAIT);
    CHECK(cancel.removedVehicle.plate == p3);
    CHECK(cancel.removedVehicle.queueTime == 3);

    const std::string afterCancel[] = {p2, p4};
    expectQueueOrder(manager.waiting(), afterCancel, 2);

    OperationResult leaveP1 = manager.lwLeave(p1, 100);
    CHECK(leaveP1.ok);
    const std::string afterPromotion[] = {p2};
    expectStackOrder(manager.park(), afterPromotion, 1);

    Vehicle promoted;
    CHECK(manager.park().top(&promoted));
    CHECK(promoted.queueTime == 2);
    CHECK(promoted.enterTime == 100);

    OperationResult arriveP5 = manager.lwArrive(p5, 101);
    CHECK(arriveP5.code == OP_OK_WAITED);
    const std::string waitingAfterP5[] = {p4, p5};
    expectQueueOrder(manager.waiting(), waitingAfterP5, 2);
}

static void testErrorsDoNotMutateState()
{
    // [lw] 所有失败操作都必须保持原状态，不能破坏停车场或便道顺序。
    const std::string parked = lwPlate(1);
    const std::string duplicateWaiting = lwPlate(100);
    const std::string extra = lwPlate(200);
    const std::string unknown = lwPlate(300);
    ParkingManager manager(1);
    CHECK(manager.lwArrive(parked, 10).code == OP_OK_PARKED);
    CHECK(manager.lwArrive(parked, 11).code == OP_ERR_DUPLICATE);

    for (int i = 0; i < WAITING_CAPACITY; ++i) {
        const std::string waitingPlate = lwPlate(100 + i);
        CHECK(manager.lwArrive(waitingPlate, 20 + i).code == OP_OK_WAITED);
    }
    CHECK(manager.lwArrive(duplicateWaiting, 50).code ==
          OP_ERR_DUPLICATE);
    CHECK(manager.lwArrive(extra, 50).code == OP_ERR_FULL);
    CHECK(manager.waiting().size() == WAITING_CAPACITY);

    CHECK(manager.lwLeave(unknown, 60).code == OP_ERR_NOT_FOUND);
    CHECK(manager.lwLeave(parked, 9).code == OP_ERR_TIME);

    const std::string expectedPark[] = {parked};
    expectStackOrder(manager.park(), expectedPark, 1);
    CHECK(manager.waiting().size() == WAITING_CAPACITY);
    CHECK(manager.temporaryStack().empty());
}

static void testTopVehicleLeavesWithoutUsingTemporaryStack()
{
    // [lw] 目标车位于栈顶时不需要辅助栈移动过程。
    const std::string p1 = lwPlate(1);
    const std::string p2 = lwPlate(2);
    ParkingManager manager(2);
    manager.lwArrive(p1, 10);
    manager.lwArrive(p2, 20);

    OperationResult result = manager.lwLeave(p2, 30);
    CHECK(result.ok);
    CHECK(result.events.size() == 1);
    CHECK(result.events[0].type == EVENT_LEAVE_PARK);
    CHECK(manager.temporaryStack().empty());

    const std::string expected[] = {p1};
    expectStackOrder(manager.park(), expected, 1);
}

static void testFeeUsesFormalParkingTime()
{
    /*
     * [lw] p1正式停车4000秒，应收费8元。
     * p2在便道等待3900秒后补位；补位后只停车1800秒，应免费。
     */
    const std::string p1 = lwPlate(1);
    const std::string p2 = lwPlate(2);
    ParkingManager manager(1);
    manager.lwArrive(p1, 1000);
    manager.lwArrive(p2, 1100);

    OperationResult leaveP1 = manager.lwLeave(p1, 5000);
    CHECK(leaveP1.ok);
    CHECK(leaveP1.fee.applicable);
    CHECK(leaveP1.fee.ok);
    CHECK(leaveP1.fee.feeCents == 800);
    CHECK(lwFormatYuan(leaveP1.fee.feeCents) == "8.00");

    Vehicle promoted;
    CHECK(manager.park().top(&promoted));
    CHECK(promoted.plate == p2);
    CHECK(promoted.queueTime == 1100);
    CHECK(promoted.enterTime == 5000);

    OperationResult leaveP2 = manager.lwLeave(p2, 6800);
    CHECK(leaveP2.ok);
    CHECK(leaveP2.fee.applicable);
    CHECK(leaveP2.fee.ok);
    CHECK(leaveP2.fee.feeCents == 0);
}

static void testPlateValidationAtEntranceAndExit()
{
    // [lw] 非法车牌不能进入；小写合法车牌入场后被规范化为大写。
    ParkingManager manager(1);
    CHECK(manager.lwArrive("A12345", 10).code == OP_ERR_INPUT);
    CHECK(manager.lwArrive(std::string(LW_SU) + "P11111", 10).code ==
          OP_ERR_INPUT);
    CHECK(manager.park().empty());

    const std::string normalized = lwPlate(1);
    const std::string lowerInput = std::string(LW_SU) + "a00001";
    CHECK(manager.lwArrive(lowerInput, 20).code == OP_OK_PARKED);

    Vehicle parked;
    CHECK(manager.park().top(&parked));
    CHECK(parked.plate == normalized);
    CHECK(manager.lwLeave(normalized, 2020).ok);
}

static void testMemberSettlementDuringExit()
{
    // [lw] V1没有免费时长，60分钟基础费4元，使用30星点后实付1元。
    const std::string plate = lwPlate(7);
    std::vector<std::string> bound;
    bound.push_back(plate);
    MembershipManager membership;
    std::string reason;
    CHECK(membership.lwAddMember("M100",
                                 LEVEL_V1,
                                 35,
                                 bound,
                                 &reason));

    ParkingManager manager(1);
    CHECK(manager.lwArrive(plate, 1000).ok);
    OperationResult leave = manager.lwLeaveWithMember(
        plate,
        1000 + 60 * 60,
        CalendarDate(2026, 12, 18),
        membership,
        true,
        3);

    CHECK(leave.ok);
    CHECK(leave.fee.feeCents == 400);
    CHECK(leave.memberSettlement.ok);
    CHECK(leave.memberSettlement.memberApplied);
    CHECK(!leave.memberSettlement.freeTimeApplied);
    CHECK(leave.memberSettlement.pearlsUsed == 30);
    CHECK(leave.memberSettlement.pearlDiscountCents == 300);
    CHECK(leave.memberSettlement.finalFeeCents == 100);

    const Member* member = membership.lwFindMemberById("M100");
    CHECK(member != NULL);
    CHECK(member->pearls == 5);
    CHECK(manager.park().empty());
    CHECK(manager.temporaryStack().empty());
}

int main()
{
    // [lw] 每个函数对应一条业务规则；任一失败都会使进程返回非零值。
    testBlockingVehicleAndPromotion();
    testDeepStackRestoration();
    testQueueCancelAndFifo();
    testErrorsDoNotMutateState();
    testTopVehicleLeavesWithoutUsingTemporaryStack();
    testFeeUsesFormalParkingTime();
    testPlateValidationAtEntranceAndExit();
    testMemberSettlementDuringExit();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed." << std::endl;
        return 1;
    }

    std::cout << "All parking core tests passed." << std::endl;
    return 0;
}
