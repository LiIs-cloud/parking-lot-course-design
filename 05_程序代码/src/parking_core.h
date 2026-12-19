/*
 * Author: lw
 * Project: Parking Lot Management System
 *
 * 个人编码约定：
 * 1. 由 lw 实现的核心业务函数使用 lw 前缀；
 * 2. 每个手写函数体入口使用 [lw] 注释标记。
 */
#ifndef PARKING_CORE_H
#define PARKING_CORE_H

#include "basic_types.h"
#include "fee_policy.h"
#include "membership.h"

#include <string>
#include <vector>

/*
 * 停车业务核心
 *
 * 本模块只负责车辆状态、停车栈、便道队列和离场让路逻辑，
 * 不直接读取键盘、不输出菜单，也不访问文件。
 * 这样后续可以在它上面接控制台界面、图形界面或动画展示。
 */
namespace parking {

// 项目约定的便道固定容量。
const int WAITING_CAPACITY = 10;

// 一辆参与停车模拟的车辆。plate 在不同模块之间作为唯一标识。
struct Vehicle {
    std::string plate;
    TimeSeconds queueTime;  // 进入便道的时刻，不参与计费
    TimeSeconds enterTime;  // 正式进入停车场的时刻，是计费起点

    Vehicle();
    Vehicle(const std::string& plateValue,
            TimeSeconds queueTimeValue,
            TimeSeconds enterTimeValue);
};

/*
 * 顺序栈。
 *
 * 同一套实现同时用于：
 * 1. 停车场：栈底是最早进入、最里面的车，栈顶是靠近出口的车；
 * 2. 辅助栈：目标车离场前，临时存放挡住出口的车辆。
 */
class SeqStack {
public:
    explicit SeqStack(int capacityValue);
    ~SeqStack();

    // 入栈前检查容量；失败时不改动栈。
    bool push(const Vehicle& vehicle);

    // 成功时将栈顶复制给 vehicle，再删除栈顶。
    bool pop(Vehicle* vehicle);

    // 只读取栈顶，不删除元素。
    bool top(Vehicle* vehicle) const;

    // 按车牌检查车辆是否在当前栈中。
    bool contains(const std::string& plate) const;

    // index=0 表示栈底，index=size-1 表示栈顶，主要用于展示和测试。
    bool findFromBottom(int index, Vehicle* vehicle) const;
    void clear();

    int size() const;
    int capacity() const;
    bool empty() const;
    bool full() const;

private:
    // 禁止按值复制整个栈，避免两个对象同时释放同一块内存。
    SeqStack(const SeqStack&);
    SeqStack& operator=(const SeqStack&);

    Vehicle* data_;
    int capacity_;
    int size_;
};

/*
 * 固定容量的循环队列，用来模拟门外的便道。
 * 使用 front、rear、count 三个变量共同管理状态，count 可以明确区分空和满。
 */
class WaitingQueue {
public:
    WaitingQueue();

    bool enqueue(const Vehicle& vehicle);
    bool dequeue(Vehicle* vehicle);
    bool front(Vehicle* vehicle) const;

    // index=0 表示队头，后续元素按排队先后排列。
    bool atFromFront(int index, Vehicle* vehicle) const;
    bool contains(const std::string& plate) const;

    // [lw] 删除队列中间任意车辆；其余车辆必须保持原来的相对顺序。
    bool lwRemoveByPlate(const std::string& plate, Vehicle* removed);
    void clear();

    int size() const;
    bool empty() const;
    bool full() const;

private:
    Vehicle data_[WAITING_CAPACITY];
    int front_;
    int rear_;
    int count_;
};

/*
 * 一次入场或离场操作会产生一个或多个事件。
 * 控制台可以只打印最终结果，后续可视化则可按事件逐个播放让路和补位过程。
 */
enum EventType {
    EVENT_ENTER_PARK,         // 车辆直接进入停车场
    EVENT_ENTER_WAIT,         // 停车场已满，车辆进入便道
    EVENT_MOVE_TO_TEMP,       // 阻挡车辆从停车场移到辅助栈
    EVENT_LEAVE_PARK,         // 目标车辆正式离场
    EVENT_RESTORE_FROM_TEMP,  // 辅助栈车辆返回停车场
    EVENT_PROMOTE_TO_PARK,    // 便道队头车辆补位进入停车场
    EVENT_CANCEL_WAIT         // 便道车辆取消排队
};

struct OperationEvent {
    EventType type;
    std::string plate;
    int position;

    OperationEvent();
    OperationEvent(EventType typeValue,
                   const std::string& plateValue,
                   int positionValue);
};

enum OperationCode {
    OP_OK_PARKED,
    OP_OK_WAITED,
    OP_OK_LEFT,
    OP_OK_CANCELLED_WAIT,
    OP_ERR_INPUT,
    OP_ERR_DUPLICATE,
    OP_ERR_FULL,
    OP_ERR_NOT_FOUND,
    OP_ERR_TIME,
    OP_ERR_FEE,
    OP_ERR_INTERNAL
};

struct OperationResult {
    bool ok;
    OperationCode code;
    std::string message;
    Vehicle removedVehicle;
    FeeBreakdown fee;  // 仅场内车辆离场时 applicable=true
    MemberSettlementResult memberSettlement; // 仅使用会员离场入口时计算
    std::vector<OperationEvent> events;

    OperationResult();
};

/*
 * 停车场业务门面。
 *
 * lwArrive() 和 lwLeave() 完成一次操作的全部状态变化后才返回结果。
 * 操作失败时不改变原有车辆顺序和便道顺序。
 */
class ParkingManager {
public:
    // [lw] 默认使用项目规则 v1.0 的收费参数；测试可传入自定义策略。
    explicit ParkingManager(int parkingCapacity,
                            const FeePolicy& feePolicy = FeePolicy());

    // [lw] now 由界面层传入：正式程序传电脑时间，测试代码传固定时间。
    OperationResult lwArrive(const std::string& plate, TimeSeconds now);
    OperationResult lwLeave(const std::string& plate, TimeSeconds now);

    /*
     * [lw] 带会员权益的离场入口。
     * 在基础费用计算后应用会员免费时长和星点抵扣，再完成车辆状态变化。
     */
    OperationResult lwLeaveWithMember(
        const std::string& plate,
        TimeSeconds now,
        const CalendarDate& settlementDate,
        MembershipManager& membership,
        bool useFreeTime,
        int requestedPearlUnits);

    int capacity() const;
    const SeqStack& park() const;
    const SeqStack& temporaryStack() const;
    const WaitingQueue& waiting() const;

    // [lw] 检查核心不变量，例如辅助栈已清空、同一车牌没有重复出现。
    bool lwValidateState(std::string* reason) const;

    // [lw] 从保存文件恢复停车场和便道，全部校验通过后才替换当前状态。
    bool lwRestoreState(const std::vector<Vehicle>& parked,
                        const std::vector<Vehicle>& waiting,
                        std::string* reason);

private:
    OperationResult lwLeaveInternal(
        const std::string& plate,
        TimeSeconds now,
        MembershipManager* membership,
        const CalendarDate* settlementDate,
        bool useFreeTime,
        int requestedPearlUnits);

    SeqStack park_;
    SeqStack temporary_;
    WaitingQueue waiting_;
    FeePolicy feePolicy_;
};

} // namespace parking

#endif
