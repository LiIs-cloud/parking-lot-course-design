/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "visualizer.h"
#include "clock.h"

#include <cstdlib>
#include <iostream>

#if defined(_WIN32) || defined(_WIN64)
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace parking {

namespace {

enum ConsoleColor {
    COLOR_DEFAULT = 7,
    COLOR_TITLE = 11,
    COLOR_OCCUPIED = 10,
    COLOR_WAITING = 14,
    COLOR_TEMP = 13,
    COLOR_EMPTY = 8,
    COLOR_EVENT = 12
};

// [lw] 切换终端颜色；Windows使用控制台API，其他平台使用ANSI转义。
void lwSetColor(ConsoleColor color)
{
#if defined(_WIN32) || defined(_WIN64)
    // [lw] 7为默认灰白，10绿，11青，12红，13紫，14黄。
    SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE),
                            static_cast<WORD>(color));
#else
    // [lw] 非Windows环境仅保留基本ANSI颜色，便于跨平台测试。
    const char* code = "\033[0m";
    switch (color) {
    case COLOR_TITLE: code = "\033[96m"; break;
    case COLOR_OCCUPIED: code = "\033[92m"; break;
    case COLOR_WAITING: code = "\033[93m"; break;
    case COLOR_TEMP: code = "\033[95m"; break;
    case COLOR_EMPTY: code = "\033[90m"; break;
    case COLOR_EVENT: code = "\033[91m"; break;
    default: code = "\033[0m"; break;
    }
    std::cout << code;
#endif
}

// [lw] 清屏并把光标放回左上角。
void lwClearConsole()
{
#if defined(_WIN32) || defined(_WIN64)
    // [lw] 用空格覆盖整个控制台缓冲区，避免system("cls")闪烁。
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (GetConsoleScreenBufferInfo(output, &info)) {
        const DWORD cells =
            static_cast<DWORD>(info.dwSize.X) *
            static_cast<DWORD>(info.dwSize.Y);
        DWORD written = 0;
        COORD home;
        home.X = 0;
        home.Y = 0;
        FillConsoleOutputCharacterA(output,
                                    ' ',
                                    cells,
                                    home,
                                    &written);
        FillConsoleOutputAttribute(output,
                                   COLOR_DEFAULT,
                                   cells,
                                   home,
                                   &written);
        SetConsoleCursorPosition(output, home);
    } else {
        std::system("cls");
    }
#else
    std::cout << "\033[2J\033[H";
#endif
}

// [lw] 动画帧之间短暂停顿，使栈和队列变化可见。
void lwSleepFrame()
{
#if defined(_WIN32) || defined(_WIN64)
    Sleep(450);
#else
    usleep(450000);
#endif
}

// [lw] 在数组中按车牌查找下标，未找到返回-1。
int lwFindVehicle(const std::vector<Vehicle>& vehicles,
                  const std::string& plate)
{
    // [lw] 展示车辆数量很少，直接顺序查找。
    for (std::size_t i = 0; i < vehicles.size(); ++i) {
        if (vehicles[i].plate == plate) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// [lw] 把时间戳转换为画面上的短时间文本。
std::string lwShortTime(TimeSeconds timestamp)
{
    // [lw] 展示格式与正式界面一致，未赋值时显示短横线。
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

// [lw] 画一条停车场边界线。
void lwDrawBoundary(char fill)
{
    // [lw] 固定宽度让不同帧的位置稳定，便于观察变化。
    std::cout << '+';
    for (int i = 0; i < 68; ++i) {
        std::cout << fill;
    }
    std::cout << '+' << std::endl;
}

// [lw] 找出车位中最靠近出口的非空车辆位置。
int lwTopOccupiedPosition(const VisualState& state)
{
    // [lw] 栈顶是最后进入、最靠近出口的车辆。
    return static_cast<int>(state.parked.size());
}

} // namespace

VisualState::VisualState()
    : capacity(0), parked(), temporary(), waiting()
{
    // [lw] 默认快照为空。
}

VisualState lwCaptureVisualState(const ParkingManager& parking)
{
    VisualState state;
    state.capacity = parking.capacity();

    // [lw] 场内和辅助栈按栈底到栈顶复制，便于按位置渲染。
    for (int i = 0; i < parking.park().size(); ++i) {
        Vehicle vehicle;
        parking.park().findFromBottom(i, &vehicle);
        state.parked.push_back(vehicle);
    }
    for (int i = 0; i < parking.temporaryStack().size(); ++i) {
        Vehicle vehicle;
        parking.temporaryStack().findFromBottom(i, &vehicle);
        state.temporary.push_back(vehicle);
    }
    for (int i = 0; i < parking.waiting().size(); ++i) {
        Vehicle vehicle;
        parking.waiting().atFromFront(i, &vehicle);
        state.waiting.push_back(vehicle);
    }
    return state;
}

void lwRenderVisualState(const VisualState& state,
                         TimeSeconds now,
                         const std::string& actionMessage)
{
    // [lw] 每次刷新重画整帧，业务状态与显示状态保持分离。
    lwClearConsole();
    lwSetColor(COLOR_TITLE);
    std::cout << "==================== 云栖广场停车场实时状态 ===================="
              << std::endl;
    lwSetColor(COLOR_DEFAULT);
    std::cout << "时间：" << lwShortTime(now)
              << "    场内：" << state.parked.size()
              << '/' << state.capacity
              << "    便道：" << state.waiting.size()
              << "/10    临时区：" << state.temporary.size()
              << std::endl;

    // [lw] 顶部明确出口和入口，下面按“靠近出口 -> 最里面”显示。
    lwSetColor(COLOR_EVENT);
    std::cout << "\n                 [ 出口 / 入口 ]" << std::endl;
    std::cout << "                        |" << std::endl;
    std::cout << "                        v" << std::endl;
    lwDrawBoundary('-');

    const int topOccupied = lwTopOccupiedPosition(state);
    for (int position = state.capacity; position >= 1; --position) {
        const bool occupied =
            position <= static_cast<int>(state.parked.size());
        std::cout << "| ";
        if (occupied) {
            const Vehicle& car = state.parked[position - 1];
            lwSetColor(COLOR_OCCUPIED);
            std::cout << "车位 " << position
                      << "  [ " << car.plate << " ]"
                      << "  入场 " << lwShortTime(car.enterTime);
            lwSetColor(COLOR_DEFAULT);
            if (position == topOccupied) {
                lwSetColor(COLOR_EVENT);
                std::cout << "  <- 栈顶/靠近出口";
                lwSetColor(COLOR_DEFAULT);
            }
        } else {
            lwSetColor(COLOR_EMPTY);
            std::cout << "车位 " << position << "  [ 空 ]";
            lwSetColor(COLOR_DEFAULT);
        }
        std::cout << std::endl;
    }
    lwDrawBoundary('-');
    std::cout << "                 [ 场内最里面 / 栈底 ]" << std::endl;

    // [lw] 辅助栈平时应为空，离场动画中会短暂出现让路车辆。
    std::cout << "\n临时让路区（辅助栈，栈顶在右）：" << std::endl;
    if (state.temporary.empty()) {
        lwSetColor(COLOR_EMPTY);
        std::cout << "  [ 空 ]" << std::endl;
        lwSetColor(COLOR_DEFAULT);
    } else {
        lwSetColor(COLOR_TEMP);
        std::cout << "  ";
        for (std::size_t i = 0; i < state.temporary.size(); ++i) {
            std::cout << "[ " << state.temporary[i].plate << " ] ";
        }
        std::cout << " <- 栈顶" << std::endl;
        lwSetColor(COLOR_DEFAULT);
    }

    // [lw] 便道从队头向队尾展开，箭头表示补位方向。
    std::cout << "\n便道等候队列（队头 -> 队尾）：" << std::endl;
    if (state.waiting.empty()) {
        lwSetColor(COLOR_EMPTY);
        std::cout << "  [ 空 ]" << std::endl;
        lwSetColor(COLOR_DEFAULT);
    } else {
        lwSetColor(COLOR_WAITING);
        std::cout << "  ";
        for (std::size_t i = 0; i < state.waiting.size(); ++i) {
            if (i > 0) {
                std::cout << " -> ";
            }
            std::cout << '[' << (i + 1) << ": "
                      << state.waiting[i].plate << ']';
        }
        std::cout << std::endl;
        lwSetColor(COLOR_DEFAULT);
    }

    lwSetColor(COLOR_TITLE);
    std::cout << "\n当前动作：" << actionMessage << std::endl;
    lwSetColor(COLOR_DEFAULT);
    lwDrawBoundary('=');
}

void lwRenderParking(const ParkingManager& parking,
                     TimeSeconds now,
                     const std::string& actionMessage)
{
    // [lw] 实时读取管理器，适合菜单查看和操作结束后的最终画面。
    lwRenderVisualState(lwCaptureVisualState(parking),
                        now,
                        actionMessage);
}

void lwBuildOperationFrames(const VisualState& before,
                            const OperationResult& result,
                            TimeSeconds now,
                            std::vector<VisualState>* frames,
                            std::vector<std::string>* messages)
{
    // [lw] 先放入操作前画面，再按事件逐个修改展示副本。
    frames->clear();
    messages->clear();
    VisualState current = before;
    frames->push_back(current);
    messages->push_back("准备执行操作");

    for (std::size_t eventIndex = 0;
         eventIndex < result.events.size();
         ++eventIndex) {
        const OperationEvent& event = result.events[eventIndex];
        std::string message;

        if (event.type == EVENT_ENTER_PARK) {
            Vehicle vehicle;
            vehicle.plate = event.plate;
            vehicle.queueTime = NO_TIME;
            vehicle.enterTime = now;
            current.parked.push_back(vehicle);
            message = event.plate + " 进入停车场";
        } else if (event.type == EVENT_ENTER_WAIT) {
            Vehicle vehicle;
            vehicle.plate = event.plate;
            vehicle.queueTime = now;
            vehicle.enterTime = NO_TIME;
            current.waiting.push_back(vehicle);
            message = event.plate + " 进入便道等候";
        } else if (event.type == EVENT_MOVE_TO_TEMP) {
            const int index =
                lwFindVehicle(current.parked, event.plate);
            if (index >= 0) {
                current.temporary.push_back(current.parked[index]);
                current.parked.erase(current.parked.begin() + index);
            }
            message = event.plate + " 让路：停车场 -> 临时辅助栈";
        } else if (event.type == EVENT_LEAVE_PARK) {
            const int index =
                lwFindVehicle(current.parked, event.plate);
            if (index >= 0) {
                current.parked.erase(current.parked.begin() + index);
            }
            message = event.plate + " 正式离场";
        } else if (event.type == EVENT_RESTORE_FROM_TEMP) {
            const int index =
                lwFindVehicle(current.temporary, event.plate);
            if (index >= 0) {
                current.parked.push_back(current.temporary[index]);
                current.temporary.erase(
                    current.temporary.begin() + index);
            }
            message = event.plate + " 返回：临时辅助栈 -> 停车场";
        } else if (event.type == EVENT_PROMOTE_TO_PARK) {
            if (!current.waiting.empty()) {
                Vehicle promoted = current.waiting.front();
                current.waiting.erase(current.waiting.begin());
                promoted.enterTime = now;
                current.parked.push_back(promoted);
            }
            message = event.plate + " 补位：便道队头 -> 停车场";
        } else if (event.type == EVENT_CANCEL_WAIT) {
            const int index =
                lwFindVehicle(current.waiting, event.plate);
            if (index >= 0) {
                current.waiting.erase(current.waiting.begin() + index);
            }
            message = event.plate + " 取消排队";
        }

        frames->push_back(current);
        messages->push_back(message);
    }
}

void lwAnimateOperation(const VisualState& before,
                        const OperationResult& result,
                        TimeSeconds now)
{
    // [lw] 控制台按照共享帧序列逐张绘制。
    std::vector<VisualState> frames;
    std::vector<std::string> messages;
    lwBuildOperationFrames(before, result, now, &frames, &messages);
    for (std::size_t i = 0; i < frames.size(); ++i) {
        lwRenderVisualState(frames[i], now, messages[i]);
        lwSleepFrame();
    }
}

} // namespace parking
