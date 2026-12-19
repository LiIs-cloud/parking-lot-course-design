/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#ifndef PARKING_VISUALIZER_H
#define PARKING_VISUALIZER_H

#include "parking_core.h"

#include <string>
#include <vector>

namespace parking {

/*
 * [lw] 可独立重放的展示状态。
 * 它只保存当前画面需要的车辆，不参与收费和业务判断。
 */
struct VisualState {
    int capacity;
    std::vector<Vehicle> parked;   // 栈底 -> 栈顶
    std::vector<Vehicle> temporary; // 辅助栈底 -> 栈顶
    std::vector<Vehicle> waiting;   // 队头 -> 队尾

    VisualState();
};

// [lw] 从停车管理器取得当前画面快照。
VisualState lwCaptureVisualState(const ParkingManager& parking);

// [lw] 根据事件生成一段可逐帧播放的状态序列。
void lwBuildOperationFrames(const VisualState& before,
                            const OperationResult& result,
                            TimeSeconds now,
                            std::vector<VisualState>* frames,
                            std::vector<std::string>* messages);

// [lw] 渲染一帧停车场控制台画面。
void lwRenderVisualState(const VisualState& state,
                         TimeSeconds now,
                         const std::string& actionMessage);

// [lw] 直接渲染管理器当前状态。
void lwRenderParking(const ParkingManager& parking,
                     TimeSeconds now,
                     const std::string& actionMessage);

/*
 * [lw] 根据离场操作产生的事件逐个重放画面。
 * 传入离场前快照，函数内部每个事件渲染一帧，最后停留在最终状态。
 */
void lwAnimateOperation(const VisualState& before,
                        const OperationResult& result,
                        TimeSeconds now);

} // namespace parking

#endif
