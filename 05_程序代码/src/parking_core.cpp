/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "parking_core.h"
#include "plate_validator.h"

#include <sstream>

namespace parking {

// 默认车辆的两个时刻均为 NO_TIME，加入对应容器时再设置。
Vehicle::Vehicle()
    : plate(), queueTime(NO_TIME), enterTime(NO_TIME)
{
    // [lw] 默认构造：表示一个尚未放入任何容器的空车辆记录。
}

Vehicle::Vehicle(const std::string& plateValue,
                 TimeSeconds queueTimeValue,
                 TimeSeconds enterTimeValue)
    : plate(plateValue),
      queueTime(queueTimeValue),
      enterTime(enterTimeValue)
{
    // [lw] 按业务字段直接构造车辆记录。
}

/*
 * 顺序栈使用动态数组保存车辆。
 * data_[0] 是栈底，data_[size_ - 1] 是栈顶。
 */
SeqStack::SeqStack(int capacityValue)
    : data_(NULL), capacity_(capacityValue), size_(0)
{
    // [lw] 根据容量一次性申请连续空间，size_ 为当前栈内车辆数。
    if (capacity_ < 0) {
        capacity_ = 0;
    }
    if (capacity_ > 0) {
        data_ = new Vehicle[capacity_];
    }
}

SeqStack::~SeqStack()
{
    // [lw] 动态数组由栈对象负责释放。
    delete[] data_;
}

bool SeqStack::push(const Vehicle& vehicle)
{
    // [lw] 顺序栈入栈：新元素放在当前 size_ 指向的空位。
    // 先检查边界；空间不足时直接返回 false，不改动原有元素。
    if (full()) {
        return false;
    }
    data_[size_] = vehicle;
    ++size_;
    return true;
}

bool SeqStack::pop(Vehicle* vehicle)
{
    // [lw] 顺序栈出栈：只删除逻辑栈顶，不移动其余元素。
    if (empty()) {
        return false;
    }
    // 先减小长度，再把刚离开的逻辑栈顶交给调用者。
    --size_;
    if (vehicle != NULL) {
        *vehicle = data_[size_];
    }
    return true;
}

bool SeqStack::top(Vehicle* vehicle) const
{
    // [lw] 读栈顶但不修改 size_。
    if (empty() || vehicle == NULL) {
        return false;
    }
    *vehicle = data_[size_ - 1];
    return true;
}

bool SeqStack::contains(const std::string& plate) const
{
    // [lw] 线性查找车牌，项目容量较小，直接遍历更容易验证顺序。
    for (int i = 0; i < size_; ++i) {
        if (data_[i].plate == plate) {
            return true;
        }
    }
    return false;
}

bool SeqStack::findFromBottom(int index, Vehicle* vehicle) const
{
    // [lw] 对外提供从栈底开始的位置访问，便于状态显示和顺序测试。
    if (index < 0 || index >= size_ || vehicle == NULL) {
        return false;
    }
    *vehicle = data_[index];
    return true;
}

void SeqStack::clear()
{
    // [lw] 清空只重置逻辑长度，数组空间仍由析构函数统一释放。
    size_ = 0;
}

int SeqStack::size() const
{
    // [lw] 返回当前元素数。
    return size_;
}

int SeqStack::capacity() const
{
    // [lw] 返回创建栈时确定的最大容量。
    return capacity_;
}

bool SeqStack::empty() const
{
    // [lw] size_ 为 0 表示空栈。
    return size_ == 0;
}

bool SeqStack::full() const
{
    // [lw] size_ 达到容量表示栈满。
    return size_ >= capacity_;
}

WaitingQueue::WaitingQueue()
    : data_(), front_(0), rear_(0), count_(0)
{
    // [lw] 空队列的 front 和 rear 都从下标 0 开始。
}

bool WaitingQueue::enqueue(const Vehicle& vehicle)
{
    // [lw] 循环队列入队：元素写入 rear，再把 rear 循环后移。
    if (full()) {
        return false;
    }

    // 循环队列走到数组末尾后回到下标 0。
    data_[rear_] = vehicle;
    rear_ = (rear_ + 1) % WAITING_CAPACITY;
    ++count_;
    return true;
}

bool WaitingQueue::dequeue(Vehicle* vehicle)
{
    // [lw] 循环队列出队：读取 front，再把 front 循环后移。
    if (empty()) {
        return false;
    }
    if (vehicle != NULL) {
        *vehicle = data_[front_];
    }
    front_ = (front_ + 1) % WAITING_CAPACITY;
    --count_;
    return true;
}

bool WaitingQueue::front(Vehicle* vehicle) const
{
    // [lw] 读队头但不删除元素。
    if (empty() || vehicle == NULL) {
        return false;
    }
    *vehicle = data_[front_];
    return true;
}

bool WaitingQueue::atFromFront(int index, Vehicle* vehicle) const
{
    // [lw] 使用取模运算把逻辑序号转换为循环数组的真实下标。
    if (index < 0 || index >= count_ || vehicle == NULL) {
        return false;
    }
    *vehicle = data_[(front_ + index) % WAITING_CAPACITY];
    return true;
}

bool WaitingQueue::contains(const std::string& plate) const
{
    // [lw] 按队头到队尾的逻辑顺序查找，不能直接从数组下标 0 开始遍历。
    for (int i = 0; i < count_; ++i) {
        if (data_[(front_ + i) % WAITING_CAPACITY].plate == plate) {
            return true;
        }
    }
    return false;
}

bool WaitingQueue::lwRemoveByPlate(const std::string& plate, Vehicle* removed)
{
    // [lw] 个人实现：临时取出、跳过目标、按原顺序重建循环队列。
    /*
     * 循环队列不能直接删除中间元素，否则 front/rear 的连续关系会被破坏。
     * 这里按队头到队尾顺序取出所有元素，跳过目标车辆，再按原顺序重建队列。
     * 重建后其余车辆的相对顺序保持不变。
     */
    if (!contains(plate)) {
        return false;
    }

    Vehicle remaining[WAITING_CAPACITY];
    int remainingCount = 0;
    bool found = false;

    while (!empty()) {
        Vehicle current;
        dequeue(&current);
        if (!found && current.plate == plate) {
            if (removed != NULL) {
                *removed = current;
            }
            found = true;
        } else {
            remaining[remainingCount] = current;
            ++remainingCount;
        }
    }

    front_ = 0;
    rear_ = 0;
    count_ = 0;
    for (int i = 0; i < remainingCount; ++i) {
        enqueue(remaining[i]);
    }
    return found;
}

void WaitingQueue::clear()
{
    // [lw] 队列为空时 front 和 rear 都回到数组起点。
    front_ = 0;
    rear_ = 0;
    count_ = 0;
}

int WaitingQueue::size() const
{
    return count_;
}

bool WaitingQueue::empty() const
{
    return count_ == 0;
}

bool WaitingQueue::full() const
{
    return count_ >= WAITING_CAPACITY;
}

OperationEvent::OperationEvent()
    : type(EVENT_ENTER_PARK), plate(), position(0)
{
    // [lw] 默认事件，仅在容器默认初始化时使用。
}

OperationEvent::OperationEvent(EventType typeValue,
                               const std::string& plateValue,
                               int positionValue)
    : type(typeValue), plate(plateValue), position(positionValue)
{
    // [lw] 记录一次可视化所需的原子动作。
}

OperationResult::OperationResult()
    : ok(false),
      code(OP_ERR_INTERNAL),
      message(),
      removedVehicle(),
      fee(),
      memberSettlement(),
      events()
{
    // [lw] 默认返回失败，调用者必须显式得到成功结果。
}

ParkingManager::ParkingManager(int parkingCapacity,
                               const FeePolicy& feePolicy)
    : park_(parkingCapacity),
      temporary_(parkingCapacity),
      waiting_(),
      feePolicy_(feePolicy)
{
    // [lw] 停车栈和辅助栈容量相同，便道容量由 WaitingQueue 固定为 10。
}

OperationResult ParkingManager::lwArrive(const std::string& plate, TimeSeconds now)
{
    // [lw] 入场统一入口：校验、查重、选择停车场或便道。
    OperationResult result;
    if (now < 0) {
        result.code = OP_ERR_INPUT;
        result.message = "time must be valid";
        return result;
    }

    // [lw] 所有入口先经过统一校验，防止同一个车牌出现两种写法。
    PlateValidationResult plateResult = lwValidatePlateUtf8(plate);
    if (!plateResult.ok) {
        result.code = OP_ERR_INPUT;
        result.message = plateResult.message;
        return result;
    }
    const std::string normalizedPlate = plateResult.normalized;

    if (park_.contains(normalizedPlate) ||
        waiting_.contains(normalizedPlate)) {
        // 同一辆车不能同时出现在停车场和便道，也不能重复排队。
        result.code = OP_ERR_DUPLICATE;
        result.message = "vehicle is already parked or waiting";
        return result;
    }

    if (!park_.full()) {
        // 直接进入停车场：记录正式入场时间，不设置便道排队时间。
        Vehicle vehicle(normalizedPlate, NO_TIME, now);
        if (!park_.push(vehicle)) {
            result.code = OP_ERR_INTERNAL;
            result.message = "failed to push vehicle into parking stack";
            return result;
        }
        result.ok = true;
        result.code = OP_OK_PARKED;
        result.message = "vehicle entered parking lot";
        result.events.push_back(
            OperationEvent(EVENT_ENTER_PARK,
                           normalizedPlate,
                           park_.size()));
        return result;
    }

    if (!waiting_.full()) {
        // 停车场已满：只记录排队时间，正式入场时间等补位时再设置。
        Vehicle vehicle(normalizedPlate, now, NO_TIME);
        if (!waiting_.enqueue(vehicle)) {
            result.code = OP_ERR_INTERNAL;
            result.message = "failed to enqueue vehicle";
            return result;
        }
        result.ok = true;
        result.code = OP_OK_WAITED;
        result.message = "parking lot is full; vehicle entered waiting queue";
        result.events.push_back(
            OperationEvent(EVENT_ENTER_WAIT,
                           normalizedPlate,
                           waiting_.size()));
        return result;
    }

    result.code = OP_ERR_FULL;
    result.message = "parking lot and waiting queue are both full";
    return result;
}

OperationResult ParkingManager::lwLeave(const std::string& plate, TimeSeconds now)
{
    // [lw] 普通离场不带会员账户，只返回基础收费结果。
    return lwLeaveInternal(plate, now, NULL, NULL, false, 0);
}

OperationResult ParkingManager::lwLeaveWithMember(
    const std::string& plate,
    TimeSeconds now,
    const CalendarDate& settlementDate,
    MembershipManager& membership,
    bool useFreeTime,
    int requestedPearlUnits)
{
    // [lw] 会员离场沿用同一套栈队列规则，只在计费阶段增加权益处理。
    return lwLeaveInternal(plate,
                           now,
                           &membership,
                           &settlementDate,
                           useFreeTime,
                           requestedPearlUnits);
}

OperationResult ParkingManager::lwLeaveInternal(
    const std::string& plate,
    TimeSeconds now,
    MembershipManager* membership,
    const CalendarDate* settlementDate,
    bool useFreeTime,
    int requestedPearlUnits)
{
    // [lw] 离场统一入口：场内走辅助栈，便道走取消排队。
    OperationResult result;
    if (now < 0) {
        result.code = OP_ERR_INPUT;
        result.message = "time must be valid";
        return result;
    }

    // [lw] 离场输入与入场使用同一个规范化函数，保证查询口径一致。
    PlateValidationResult plateResult = lwValidatePlateUtf8(plate);
    if (!plateResult.ok) {
        result.code = OP_ERR_INPUT;
        result.message = plateResult.message;
        return result;
    }
    const std::string normalizedPlate = plateResult.normalized;

    if (park_.contains(normalizedPlate)) {
        /*
         * 在移动任何车辆之前检查离场时间，保证时间非法时现场完全不变。
         */
        TimeSeconds targetEnterTime = NO_TIME;
        for (int i = 0; i < park_.size(); ++i) {
            Vehicle candidate;
            park_.findFromBottom(i, &candidate);
            if (candidate.plate == normalizedPlate) {
                targetEnterTime = candidate.enterTime;
                if (now < candidate.enterTime) {
                    result.code = OP_ERR_TIME;
                    result.message = "leave time is earlier than parking time";
                    return result;
                }
            }
        }

        if (!temporary_.empty()) {
            result.code = OP_ERR_INTERNAL;
            result.message = "temporary stack is not empty";
            return result;
        }

        /*
         * [lw] 先完成费用计算，再移动和删除车辆。
         * 这样收费参数异常时可以直接返回，停车场与辅助栈都不会留下半成品。
         */
        FeeBreakdown feeResult =
            lwCalculateBaseFee(now - targetEnterTime, feePolicy_);
        if (!feeResult.ok) {
            result.code = OP_ERR_FEE;
            result.message = feeResult.message;
            result.fee = feeResult;
            return result;
        }
        result.fee = feeResult;

        /*
         * [lw] 带会员时，以同一段正式停车秒数继续计算权益。
         * 只有会员结算成功才继续移动车辆，避免扣了星点却离场失败。
         */
        if (membership != NULL && settlementDate != NULL) {
            MemberSettlementResult memberResult =
                membership->lwSettleByPlate(
                    normalizedPlate,
                    now - targetEnterTime,
                    *settlementDate,
                    useFreeTime,
                    requestedPearlUnits,
                    feePolicy_);
            result.memberSettlement = memberResult;
            if (!memberResult.ok) {
                result.code = OP_ERR_FEE;
                result.message = memberResult.message;
                return result;
            }
        }

        Vehicle current;

        /*
         * 把目标车上方的车辆依次压入辅助栈。
         * 例如栈底到栈顶为 A、B、C、D，目标为 B：
         * D、C 依次进入辅助栈，辅助栈栈顶最后是 C。
         */
        while (park_.top(&current) &&
               current.plate != normalizedPlate) {
            if (!park_.pop(&current) || !temporary_.push(current)) {
                result.code = OP_ERR_INTERNAL;
                result.message = "failed while moving blocking vehicle";
                return result;
            }
            result.events.push_back(
                OperationEvent(EVENT_MOVE_TO_TEMP,
                               current.plate,
                               temporary_.size()));
        }

        Vehicle leaving;
        if (!park_.pop(&leaving) ||
            leaving.plate != normalizedPlate) {
            result.code = OP_ERR_INTERNAL;
            result.message = "failed to remove target vehicle";
            return result;
        }
        result.events.push_back(
            OperationEvent(EVENT_LEAVE_PARK, leaving.plate, 0));

        Vehicle restoring;

        /*
         * 从辅助栈弹出时顺序正好反转回来：先恢复 C，再恢复 D。
         * 因此停车场最终从 A、B、C、D 变为 A、C、D，其余车辆次序不变。
         */
        while (temporary_.pop(&restoring)) {
            if (!park_.push(restoring)) {
                result.code = OP_ERR_INTERNAL;
                result.message = "failed while restoring blocking vehicle";
                return result;
            }
            result.events.push_back(
                OperationEvent(EVENT_RESTORE_FROM_TEMP,
                               restoring.plate,
                               park_.size()));
        }

        Vehicle promoted;
        if (waiting_.dequeue(&promoted)) {
            /*
             * 补位时刻才是该车正式进入停车场的时刻；便道等待时间不计费。
             * queueTime 保留，用于展示和审计等待过程。
             */
            promoted.enterTime = now;
            if (!park_.push(promoted)) {
                result.code = OP_ERR_INTERNAL;
                result.message = "failed to promote waiting vehicle";
                return result;
            }
            result.events.push_back(
                OperationEvent(EVENT_PROMOTE_TO_PARK,
                               promoted.plate,
                               park_.size()));
        }

        result.ok = true;
        result.code = OP_OK_LEFT;
        result.message = "vehicle left the parking lot";
        result.removedVehicle = leaving;
        return result;
    }

    Vehicle cancelled;
    if (waiting_.lwRemoveByPlate(normalizedPlate, &cancelled)) {
        // 便道车辆取消排队不生成停车费用，只返回取消事件和原排队信息。
        result.ok = true;
        result.code = OP_OK_CANCELLED_WAIT;
        result.message = "waiting vehicle was cancelled without charge";
        result.removedVehicle = cancelled;
        result.events.push_back(
            OperationEvent(EVENT_CANCEL_WAIT,
                           normalizedPlate,
                           0));
        return result;
    }

    result.code = OP_ERR_NOT_FOUND;
    result.message = "vehicle is not in the parking lot or waiting queue";
    return result;
}

int ParkingManager::capacity() const
{
    // [lw] 返回停车栈容量。
    return park_.capacity();
}

const SeqStack& ParkingManager::park() const
{
    // [lw] 只读暴露停车场，外部界面不能直接修改栈内顺序。
    return park_;
}

const SeqStack& ParkingManager::temporaryStack() const
{
    // [lw] 辅助栈正常时应为空，主要用于测试和界面观察。
    return temporary_;
}

const WaitingQueue& ParkingManager::waiting() const
{
    // [lw] 只读暴露便道队列。
    return waiting_;
}

bool ParkingManager::lwValidateState(std::string* reason) const
{
    // [lw] 状态自检：每次关键操作后都可验证栈、队列和辅助栈不变量。
    /*
     * 每次离场都必须在返回前清空辅助栈。
     * 如果这里失败，说明上一次操作中途出错，后续不应继续调度。
     */
    if (!temporary_.empty()) {
        if (reason != NULL) {
            *reason = "temporary stack must be empty after an operation";
        }
        return false;
    }
    if (park_.size() > park_.capacity() ||
        waiting_.size() > WAITING_CAPACITY) {
        if (reason != NULL) {
            *reason = "container size exceeds capacity";
        }
        return false;
    }

    for (int i = 0; i < park_.size(); ++i) {
        // 场内车辆必须有正式入场时间，并且场内车牌不能重复。
        Vehicle left;
        park_.findFromBottom(i, &left);
        if (left.plate.empty() || left.enterTime < 0) {
            if (reason != NULL) {
                *reason = "invalid parked vehicle data";
            }
            return false;
        }
        for (int j = i + 1; j < park_.size(); ++j) {
            Vehicle right;
            park_.findFromBottom(j, &right);
            if (left.plate == right.plate) {
                if (reason != NULL) {
                    *reason = "duplicate plate inside parking stack";
                }
                return false;
            }
        }
    }

    for (int i = 0; i < waiting_.size(); ++i) {
        // 便道车辆只要求有排队时间；它们还不能拥有正式入场时间。
        Vehicle left;
        waiting_.atFromFront(i, &left);
        if (left.plate.empty() || left.queueTime < 0) {
            if (reason != NULL) {
                *reason = "invalid waiting vehicle data";
            }
            return false;
        }
        if (park_.contains(left.plate)) {
            // 同一个车牌不能同时存在于两个活动容器中。
            if (reason != NULL) {
                *reason = "same plate exists in parking stack and waiting queue";
            }
            return false;
        }
        for (int j = i + 1; j < waiting_.size(); ++j) {
            Vehicle right;
            waiting_.atFromFront(j, &right);
            if (left.plate == right.plate) {
                if (reason != NULL) {
                    *reason = "duplicate plate inside waiting queue";
                }
                return false;
            }
        }
    }

    return true;
}

bool ParkingManager::lwRestoreState(const std::vector<Vehicle>& parked,
                                    const std::vector<Vehicle>& waiting,
                                    std::string* reason)
{
    // [lw] 先完整校验文件数据，失败时不破坏管理器原有状态。
    if (parked.size() > static_cast<std::size_t>(park_.capacity())) {
        if (reason != NULL) {
            *reason = "saved parked vehicles exceed configured capacity";
        }
        return false;
    }
    if (waiting.size() > static_cast<std::size_t>(WAITING_CAPACITY)) {
        if (reason != NULL) {
            *reason = "saved waiting vehicles exceed queue capacity";
        }
        return false;
    }
    if (!temporary_.empty()) {
        if (reason != NULL) {
            *reason = "temporary stack must be empty before restoring state";
        }
        return false;
    }

    for (std::size_t i = 0; i < parked.size(); ++i) {
        const Vehicle& vehicle = parked[i];
        PlateValidationResult plateResult =
            lwValidatePlateUtf8(vehicle.plate);
        if (!plateResult.ok ||
            plateResult.normalized != vehicle.plate ||
            vehicle.enterTime < 0 ||
            (vehicle.queueTime != NO_TIME &&
             (vehicle.queueTime < 0 ||
              vehicle.queueTime > vehicle.enterTime))) {
            if (reason != NULL) {
                *reason = "saved parked vehicle fields are invalid";
            }
            return false;
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (parked[j].plate == vehicle.plate) {
                if (reason != NULL) {
                    *reason = "duplicate plate in saved parking stack";
                }
                return false;
            }
        }
        for (std::size_t j = 0; j < waiting.size(); ++j) {
            if (waiting[j].plate == vehicle.plate) {
                if (reason != NULL) {
                    *reason = "plate appears in both saved parking and waiting data";
                }
                return false;
            }
        }
    }

    for (std::size_t i = 0; i < waiting.size(); ++i) {
        const Vehicle& vehicle = waiting[i];
        PlateValidationResult plateResult =
            lwValidatePlateUtf8(vehicle.plate);
        if (!plateResult.ok ||
            plateResult.normalized != vehicle.plate ||
            vehicle.queueTime < 0 ||
            vehicle.enterTime != NO_TIME) {
            if (reason != NULL) {
                *reason = "saved waiting vehicle fields are invalid";
            }
            return false;
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (waiting[j].plate == vehicle.plate) {
                if (reason != NULL) {
                    *reason = "duplicate plate in saved waiting queue";
                }
                return false;
            }
        }
    }

    // [lw] 校验全部通过后再提交，顺序与文件中的栈底到栈顶、队头到队尾一致。
    park_.clear();
    waiting_.clear();
    for (std::size_t i = 0; i < parked.size(); ++i) {
        park_.push(parked[i]);
    }
    for (std::size_t i = 0; i < waiting.size(); ++i) {
        waiting_.enqueue(waiting[i]);
    }
    return true;
}

} // namespace parking
