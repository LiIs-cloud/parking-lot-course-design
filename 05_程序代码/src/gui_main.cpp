/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "instance_lock.h"
#include "service.h"
#include "visualizer.h"

#include <windows.h>

#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>
#include <memory>

using namespace parking;

namespace {

enum ControlId {
    ID_PLATE_EDIT = 1001,
    ID_USE_FREE = 1002,
    ID_PEARL_UNITS = 1003,
    ID_ARRIVE = 1101,
    ID_LEAVE = 1102,
    ID_REFRESH = 1103,
    ID_SAVE = 1104,
    ID_EXIT = 1105,
    ID_RANDOM_ARRIVE = 1106,
    ID_RANDOM_LEAVE = 1107,
    ID_MEMBER_ID = 1201,
    ID_MEMBER_LEVEL = 1202,
    ID_MEMBER_PEARLS = 1203,
    ID_MEMBER_DELTA = 1204,
    ID_ADD_MEMBER = 1301,
    ID_BIND_PLATE = 1302,
    ID_UNBIND_PLATE = 1303,
    ID_ADJUST_PEARLS = 1304,
    ID_LOG = 1401
};

const UINT_PTR ANIMATION_TIMER = 1;
const UINT_PTR CLOCK_TIMER = 2;
const UINT WM_RUN_NEXT_BATCH = WM_APP + 41;

enum BatchMode {
    BATCH_NONE,
    BATCH_RANDOM_ARRIVE,
    BATCH_RANDOM_LEAVE
};

struct GuiContext {
    ParkingService* service;
    HWND window;
    HWND plateEdit;
    HWND useFreeCheck;
    HWND pearlEdit;
    HWND memberIdEdit;
    HWND memberLevelEdit;
    HWND memberPearlsEdit;
    HWND memberDeltaEdit;
    HWND logEdit;
    HFONT font;
    VisualState displayState;
    TimeSeconds displayNow;
    std::vector<VisualState> frames;
    std::vector<std::string> messages;
    std::size_t frameIndex;
    bool animating;
    std::string actionMessage;
    int batchMode;
    int batchRemaining;
    int hoverPosition;
    int hoverWaitingIndex;
    bool trackingMouse;

    GuiContext()
        : service(NULL),
          window(NULL),
          plateEdit(NULL),
          useFreeCheck(NULL),
          pearlEdit(NULL),
          memberIdEdit(NULL),
          memberLevelEdit(NULL),
          memberPearlsEdit(NULL),
          memberDeltaEdit(NULL),
          logEdit(NULL),
          font(NULL),
          displayState(),
          displayNow(0),
          frames(),
          messages(),
          frameIndex(0),
          animating(false),
          actionMessage(),
          batchMode(BATCH_NONE),
          batchRemaining(0),
          hoverPosition(-1),
          hoverWaitingIndex(-1),
          trackingMouse(false)
    {
    }
};

GuiContext g_context;

// [lw] UTF-8业务字符串转Windows宽字符。
std::wstring lwUtf8ToWide(const std::string& input)
{
    // [lw] 空字符串直接返回，避免调用系统转换API。
    if (input.empty()) {
        return L"";
    }
    const int length = MultiByteToWideChar(
        CP_UTF8, 0, input.c_str(), -1, NULL, 0);
    if (length <= 0) {
        return L"(编码错误)";
    }
    std::wstring output(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8,
                        0,
                        input.c_str(),
                        -1,
                        &output[0],
                        length);
    if (!output.empty() && output[output.size() - 1] == L'\0') {
        output.erase(output.size() - 1);
    }
    return output;
}

// [lw] Windows宽字符转UTF-8业务字符串。
std::string lwWideToUtf8(const std::wstring& input)
{
    // [lw] 空字符串直接返回。
    if (input.empty()) {
        return "";
    }
    const int length = WideCharToMultiByte(
        CP_UTF8, 0, input.c_str(), -1, NULL, 0, NULL, NULL);
    if (length <= 0) {
        return "";
    }
    std::string output(static_cast<std::size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8,
                        0,
                        input.c_str(),
                        -1,
                        &output[0],
                        length,
                        NULL,
                        NULL);
    if (!output.empty() && output[output.size() - 1] == '\0') {
        output.erase(output.size() - 1);
    }
    return output;
}

// [lw] 读取Edit控件文本。
std::wstring lwGetControlText(HWND control)
{
    // [lw] 编辑框长度最大4096字符，足够车牌和会员编号。
    const int length = GetWindowTextLengthW(control);
    if (length <= 0) {
        return L"";
    }
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    GetWindowTextW(control, &text[0], length + 1);
    text.resize(static_cast<std::size_t>(length));
    return text;
}

// [lw] 向日志编辑框追加一行。
void lwAppendLog(const std::wstring& line)
{
    // [lw] 将插入点放到末尾，再追加文本。
    const int length = GetWindowTextLengthW(g_context.logEdit);
    SendMessageW(g_context.logEdit,
                 EM_SETSEL,
                 static_cast<WPARAM>(length),
                 static_cast<LPARAM>(length));
    std::wstring text = line + L"\r\n";
    SendMessageW(g_context.logEdit,
                 EM_REPLACESEL,
                 FALSE,
                 reinterpret_cast<LPARAM>(text.c_str()));
}

// [lw] 创建统一字体的子控件。
HWND lwCreateControl(const wchar_t* className,
                     const wchar_t* text,
                     DWORD style,
                     int x,
                     int y,
                     int width,
                     int height,
                     int id)
{
    // [lw] 父窗口统一为GUI主窗口，创建后设置字体。
    HWND control = CreateWindowExW(
        0,
        className,
        text,
        WS_CHILD | WS_VISIBLE | style,
        x,
        y,
        width,
        height,
        g_context.window,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(NULL),
        NULL);
    if (control != NULL && g_context.font != NULL) {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g_context.font), TRUE);
    }
    return control;
}

// [lw] 创建全部输入框、按钮和日志框。
void lwCreateControls()
{
    // [lw] 第一行：车辆操作。
    lwCreateControl(L"STATIC", L"车牌：", 0, 24, 568, 55, 26, 0);
    g_context.plateEdit =
        lwCreateControl(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL,
                        82, 564, 190, 28, ID_PLATE_EDIT);
    g_context.useFreeCheck =
        lwCreateControl(L"BUTTON", L"使用会员免费时长",
                        BS_AUTOCHECKBOX, 284, 566, 150, 26, ID_USE_FREE);
    SendMessageW(g_context.useFreeCheck, BM_SETCHECK, BST_CHECKED, 0);

    lwCreateControl(L"STATIC", L"星点抵扣(元)：", 0, 438, 568, 105, 26, 0);
    g_context.pearlEdit =
        lwCreateControl(L"EDIT", L"0", WS_BORDER | ES_NUMBER,
                        548, 564, 55, 28, ID_PEARL_UNITS);

    lwCreateControl(L"BUTTON", L"车辆入场", BS_PUSHBUTTON,
                    612, 562, 82, 32, ID_ARRIVE);
    lwCreateControl(L"BUTTON", L"车辆离场", BS_PUSHBUTTON,
                    698, 562, 82, 32, ID_LEAVE);
    lwCreateControl(L"BUTTON", L"随机入场5辆", BS_PUSHBUTTON,
                    784, 562, 112, 32, ID_RANDOM_ARRIVE);
    lwCreateControl(L"BUTTON", L"随机离场5辆", BS_PUSHBUTTON,
                    900, 562, 112, 32, ID_RANDOM_LEAVE);
    lwCreateControl(L"BUTTON", L"刷新画面", BS_PUSHBUTTON,
                    1016, 562, 76, 32, ID_REFRESH);
    lwCreateControl(L"BUTTON", L"立即保存", BS_PUSHBUTTON,
                    1096, 562, 76, 32, ID_SAVE);
    lwCreateControl(L"BUTTON", L"退出", BS_PUSHBUTTON,
                    1176, 562, 64, 32, ID_EXIT);

    // [lw] 第二行：会员管理。
    lwCreateControl(L"STATIC", L"会员编号：", 0, 24, 614, 82, 24, 0);
    g_context.memberIdEdit =
        lwCreateControl(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL,
                        108, 610, 90, 26, ID_MEMBER_ID);
    lwCreateControl(L"STATIC", L"等级V1-V5：", 0, 210, 614, 72, 24, 0);
    g_context.memberLevelEdit =
        lwCreateControl(L"EDIT", L"3", WS_BORDER | ES_NUMBER,
                        286, 610, 40, 26, ID_MEMBER_LEVEL);
    lwCreateControl(L"STATIC", L"初始星点：", 0, 336, 614, 78, 24, 0);
    g_context.memberPearlsEdit =
        lwCreateControl(L"EDIT", L"0", WS_BORDER | ES_NUMBER,
                        418, 610, 72, 26, ID_MEMBER_PEARLS);
    lwCreateControl(L"STATIC", L"调整量：", 0, 500, 614, 68, 24, 0);
    g_context.memberDeltaEdit =
        lwCreateControl(L"EDIT", L"0", WS_BORDER,
                        568, 610, 68, 26, ID_MEMBER_DELTA);

    lwCreateControl(L"BUTTON", L"新增会员", BS_PUSHBUTTON,
                    650, 608, 88, 30, ID_ADD_MEMBER);
    lwCreateControl(L"BUTTON", L"绑定车牌", BS_PUSHBUTTON,
                    744, 608, 88, 30, ID_BIND_PLATE);
    lwCreateControl(L"BUTTON", L"解绑车牌", BS_PUSHBUTTON,
                    838, 608, 88, 30, ID_UNBIND_PLATE);
    lwCreateControl(L"BUTTON", L"调整星点", BS_PUSHBUTTON,
                    932, 608, 88, 30, ID_ADJUST_PEARLS);

    // [lw] 底部日志显示收费、会员和让路事件。
    g_context.logEdit =
        lwCreateControl(L"EDIT", L"",
                        WS_BORDER | WS_VSCROLL | ES_MULTILINE |
                            ES_AUTOVSCROLL | ES_READONLY,
                        24, 658, 1212, 118, ID_LOG);
}

// [lw] 从服务快照转换出图形界面画布状态。
VisualState lwVisualFromSnapshot(const ServiceSnapshot& snapshot)
{
    // [lw] 临时区在新操作前为空，动画帧中再显示。
    VisualState state;
    state.capacity = snapshot.capacity;
    state.parked = snapshot.parked;
    state.waiting = snapshot.waiting;
    return state;
}

// [lw] 刷新当前服务画面。
void lwRefreshDisplay(const std::wstring& message)
{
    // [lw] 不在动画期间时直接读取最新服务快照。
    if (!g_context.animating) {
        ServiceSnapshot snapshot = g_context.service->lwSnapshot();
        g_context.displayState = lwVisualFromSnapshot(snapshot);
        g_context.displayNow = snapshot.now;
    }
    g_context.actionMessage = lwWideToUtf8(message);
    InvalidateRect(g_context.window, NULL, FALSE);
}

// [lw] 启动逐帧动画。
void lwStartAnimation(const VisualState& before,
                      const OperationResult& result,
                      TimeSeconds now,
                      const std::wstring& summary)
{
    // [lw] 先清空旧帧，再生成新序列。
    g_context.frames.clear();
    g_context.messages.clear();
    lwBuildOperationFrames(before,
                           result,
                           now,
                           &g_context.frames,
                           &g_context.messages);
    if (g_context.frames.empty()) {
        lwRefreshDisplay(summary);
        return;
    }
    if (!summary.empty()) {
        g_context.messages[g_context.messages.size() - 1] =
            lwWideToUtf8(summary);
    }
    g_context.frameIndex = 0;
    g_context.hoverPosition = -1;
    g_context.hoverWaitingIndex = -1;
    g_context.displayState = g_context.frames[0];
    g_context.displayNow = now;
    if (!g_context.messages.empty()) {
        g_context.actionMessage = g_context.messages[0];
    }
    g_context.animating = true;
    const UINT interval =
        g_context.batchMode != BATCH_NONE ? 280U : 500U;
    SetTimer(g_context.window, ANIMATION_TIMER, interval, NULL);
    InvalidateRect(g_context.window, NULL, FALSE);
}

// [lw] 解析整数编辑框。
int lwReadIntControl(HWND control, int fallback)
{
    // [lw] 非法输入使用调用者提供的默认值，避免GUI崩溃。
    const std::wstring text = lwGetControlText(control);
    if (text.empty()) {
        return fallback;
    }
    wchar_t* end = NULL;
    const long value = wcstol(text.c_str(), &end, 10);
    if (end == text.c_str()) {
        return fallback;
    }
    return static_cast<int>(value);
}

// [lw] 按指定车牌办理入场并播放动画，供手工输入和随机演示共用。
bool lwExecuteArrive(const std::string& plate)
{
    // [lw] 入场前保存展示快照，操作成功后播放完整事件动画。
    const VisualState before =
        lwVisualFromSnapshot(g_context.service->lwSnapshot());
    TimeSeconds now = NO_TIME;
    OperationResult result =
        g_context.service->lwArrive(plate, &now);
    if (!result.ok) {
        const std::wstring message =
            L"入场失败：" + lwUtf8ToWide(result.message);
        lwRefreshDisplay(message);
        lwAppendLog(message);
        return false;
    }
    const std::wstring summary =
        L"入场成功：" + lwUtf8ToWide(result.events.back().plate);
    lwStartAnimation(before, result, now, summary);
    lwAppendLog(summary);
    return true;
}

// [lw] 处理手工输入入场。
void lwActionArrive()
{
    // [lw] 读取输入车牌，成功后清空编辑框便于继续录入。
    const std::string plate =
        lwWideToUtf8(lwGetControlText(g_context.plateEdit));
    if (lwExecuteArrive(plate)) {
        SetWindowTextW(g_context.plateEdit, L"");
    }
}

// [lw] 按指定车牌和结算参数办理离场、便道取消并播放动画。
bool lwExecuteLeave(const std::string& plate,
                    bool useFree,
                    int pearlUnits)
{
    // [lw] 离场前保存展示快照，业务结果成功后再播放让路、恢复和补位。
    const VisualState before =
        lwVisualFromSnapshot(g_context.service->lwSnapshot());
    ParkingRecord record;
    TimeSeconds now = NO_TIME;
    OperationResult result =
        g_context.service->lwLeave(plate,
                                   useFree,
                                   pearlUnits < 0 ? 0 : pearlUnits,
                                   &record,
                                   &now);
    if (!result.ok) {
        const std::wstring message =
            L"离场失败：" + lwUtf8ToWide(result.message);
        lwRefreshDisplay(message);
        lwAppendLog(message);
        return false;
    }

    std::wstring summary;
    if (result.code == OP_OK_CANCELLED_WAIT) {
        summary = L"便道车辆已取消排队：" +
                  lwUtf8ToWide(result.removedVehicle.plate);
    } else {
        std::wostringstream stream;
        stream << L"离场结算："
               << lwUtf8ToWide(record.plate)
               << L"，实付 "
               << lwUtf8ToWide(lwFormatYuan(record.finalFeeCents))
               << L" 元";
        if (record.memberApplied) {
            stream << L"，免费 " << record.freeMinutesApplied
                   << L" 分钟，星点 " << record.pearlsUsed;
        }
        summary = stream.str();
    }
    lwStartAnimation(before, result, now, summary);
    lwAppendLog(summary);
    return true;
}

// [lw] 处理手工输入离场、便道取消和会员结算。
void lwActionLeave()
{
    // [lw] 会员免费和星点抵扣由复选框及编辑框控制。
    const std::string plate =
        lwWideToUtf8(lwGetControlText(g_context.plateEdit));
    const bool useFree =
        SendMessageW(g_context.useFreeCheck, BM_GETCHECK, 0, 0) ==
        BST_CHECKED;
    const int pearlUnits =
        lwReadIntControl(g_context.pearlEdit, 0);
    lwExecuteLeave(plate, useFree, pearlUnits < 0 ? 0 : pearlUnits);
}

bool lwBatchPlateExists(const ServiceSnapshot& snapshot,
                        const std::string& plate)
{
    // [lw] 随机车牌必须避开场内、便道和会员已绑定车牌，保证演示操作成功。
    for (std::size_t i = 0; i < snapshot.parked.size(); ++i) {
        if (snapshot.parked[i].plate == plate) return true;
    }
    for (std::size_t i = 0; i < snapshot.waiting.size(); ++i) {
        if (snapshot.waiting[i].plate == plate) return true;
    }
    for (std::size_t i = 0; i < snapshot.members.size(); ++i) {
        for (std::size_t j = 0;
             j < snapshot.members[i].boundPlates.size();
             ++j) {
            if (snapshot.members[i].boundPlates[j] == plate) return true;
        }
    }
    return false;
}

std::string lwRandomDemoPlate(const ServiceSnapshot& snapshot)
{
    // [lw] 生成江苏普通号牌；固定随机种子后由调用方处理极小概率重复。
    static const char* const letters = "ABEGU";
    static const char LW_SU[] = "\xE8\x8B\x8F";
    for (int attempt = 0; attempt < 1000; ++attempt) {
        std::string plate(LW_SU);
        plate += letters[std::rand() % 5];
        plate += static_cast<char>('1' + std::rand() % 9);
        for (int digit = 0; digit < 4; ++digit) {
            plate += static_cast<char>('0' + std::rand() % 10);
        }
        if (!lwBatchPlateExists(snapshot, plate)) {
            return plate;
        }
    }
    return "";
}

bool lwRunBatchArrival()
{
    // [lw] 每次只提交一辆，下一辆等上一辆动画结束后再生成。
    const ServiceSnapshot snapshot = g_context.service->lwSnapshot();
    const std::string plate = lwRandomDemoPlate(snapshot);
    if (plate.empty()) {
        const std::wstring message = L"无法生成可用随机车牌，演示结束";
        lwRefreshDisplay(message);
        lwAppendLog(message);
        return false;
    }
    return lwExecuteArrive(plate);
}

bool lwRunBatchDeparture()
{
    // [lw] 场内有车时随机选一辆离场，可展示任意车位让路；否则取消便道排队。
    const ServiceSnapshot snapshot = g_context.service->lwSnapshot();
    if (!snapshot.parked.empty()) {
        const std::size_t index =
            static_cast<std::size_t>(std::rand()) % snapshot.parked.size();
        return lwExecuteLeave(snapshot.parked[index].plate, false, 0);
    }
    if (!snapshot.waiting.empty()) {
        const std::size_t index =
            static_cast<std::size_t>(std::rand()) % snapshot.waiting.size();
        return lwExecuteLeave(snapshot.waiting[index].plate, false, 0);
    }
    const std::wstring message = L"当前没有可离场车辆，随机离场演示结束";
    lwRefreshDisplay(message);
    lwAppendLog(message);
    return false;
}

void lwRunNextBatchOperation()
{
    // [lw] 上一次动画完成后才执行下一辆，保证五辆车的动作可以逐帧观察。
    if (g_context.batchMode == BATCH_NONE ||
        g_context.batchRemaining <= 0) {
        return;
    }
    --g_context.batchRemaining;
    const bool started =
        g_context.batchMode == BATCH_RANDOM_ARRIVE
            ? lwRunBatchArrival()
            : lwRunBatchDeparture();
    if (!started) {
        g_context.batchMode = BATCH_NONE;
        g_context.batchRemaining = 0;
    }
}

void lwStartRandomBatch(int mode)
{
    // [lw] 不在动画期间时开始五辆随机演示，按钮重复点击不会叠加任务。
    static bool randomSeeded = false;
    if (!randomSeeded) {
        std::srand(static_cast<unsigned int>(GetTickCount()) ^
                   static_cast<unsigned int>(GetCurrentProcessId()));
        randomSeeded = true;
    }
    if (g_context.animating || g_context.batchMode != BATCH_NONE) {
        lwAppendLog(L"请等待当前动画或随机演示结束。");
        return;
    }
    g_context.batchMode = mode;
    g_context.batchRemaining = 5;
    lwAppendLog(mode == BATCH_RANDOM_ARRIVE
                    ? L"开始随机入场 5 辆演示。"
                    : L"开始随机离场 5 辆演示。");
    lwRunNextBatchOperation();
}

// [lw] 保存数据并刷新日志。
void lwActionSave()
{
    // [lw] 调用线程安全服务保存。
    std::string reason;
    if (g_context.service->lwSave(&reason)) {
        lwAppendLog(L"保存成功。");
    } else {
        lwAppendLog(L"保存失败：" + lwUtf8ToWide(reason));
    }
}

// [lw] 处理会员管理按钮。
void lwActionMember(int controlId)
{
    // [lw] 新增、绑定、解绑和调整余额都通过服务层统一加锁。
    std::string reason;
    const std::string memberId =
        lwWideToUtf8(lwGetControlText(g_context.memberIdEdit));
    const std::string plate =
        lwWideToUtf8(lwGetControlText(g_context.plateEdit));
    if (controlId == ID_ADD_MEMBER) {
        std::vector<std::string> plates;
        const int level =
            lwReadIntControl(g_context.memberLevelEdit, 3);
        const int pearls =
            lwReadIntControl(g_context.memberPearlsEdit, 0);
        if (g_context.service->lwAddMember(
                memberId,
                static_cast<MemberLevel>(level),
                pearls,
                plates,
                &reason)) {
            lwAppendLog(L"会员新增成功：" + lwUtf8ToWide(memberId));
        } else {
            lwAppendLog(L"会员新增失败：" + lwUtf8ToWide(reason));
        }
    } else if (controlId == ID_BIND_PLATE) {
        if (g_context.service->lwBindPlate(memberId, plate, &reason)) {
            lwAppendLog(L"绑定成功：" + lwUtf8ToWide(memberId) +
                        L" -> " + lwUtf8ToWide(plate));
        } else {
            lwAppendLog(L"绑定失败：" + lwUtf8ToWide(reason));
        }
    } else if (controlId == ID_UNBIND_PLATE) {
        if (g_context.service->lwUnbindPlate(memberId, plate, &reason)) {
            lwAppendLog(L"解绑成功：" + lwUtf8ToWide(plate));
        } else {
            lwAppendLog(L"解绑失败：" + lwUtf8ToWide(reason));
        }
    } else if (controlId == ID_ADJUST_PEARLS) {
        const int delta =
            lwReadIntControl(g_context.memberDeltaEdit, 0);
        if (g_context.service->lwAdjustPearls(
                memberId, delta, &reason)) {
            lwAppendLog(L"星点调整成功。");
        } else {
            lwAppendLog(L"星点调整失败：" + lwUtf8ToWide(reason));
        }
    }
}

// [lw] 绘制面板背景和标题。
void lwDrawPanel(HDC dc, int left, int top, int right, int bottom,
                 const wchar_t* title)
{
    // [lw] 面板采用浅色底和深色边框，保持文字清晰。
    HBRUSH background = CreateSolidBrush(RGB(246, 248, 251));
    RECT rect;
    SetRect(&rect, left, top, right, bottom);
    FillRect(dc, &rect, background);
    DeleteObject(background);
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(190, 200, 214));
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
    Rectangle(dc, left, top, right, bottom);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(27, 77, 121));
    RECT titleRect;
    SetRect(&titleRect, left + 12, top + 8, right - 12, top + 32);
    DrawTextW(dc, title, -1, &titleRect, DT_LEFT | DT_VCENTER);
}

// [lw] 把秒数转换成适合车位卡片显示的时长。
std::wstring lwDurationText(TimeSeconds seconds)
{
    // [lw] 负数表示没有有效入场时间。
    if (seconds < 0) {
        return L"-";
    }
    const long longValue = static_cast<long>(seconds / 60);
    const long hours = longValue / 60;
    const long minutes = longValue % 60;
    std::wostringstream stream;
    if (hours > 0) {
        stream << hours << L"小时";
        if (minutes > 0) {
            stream << minutes << L"分";
        }
    } else {
        stream << minutes << L"分钟";
    }
    return stream.str();
}

// [lw] 把整数转换为宽字符串，保持C++98兼容。
std::wstring lwIntText(int value)
{
    // [lw] 避免使用C++11的std::to_wstring。
    std::wostringstream stream;
    stream << value;
    return stream.str();
}

// [lw] 判断两个时间戳是否为同一个本地自然日。
bool lwSameLocalDate(TimeSeconds left, TimeSeconds right)
{
    // [lw] 通过统一日期转换比较年月日。
    CalendarDate a;
    CalendarDate b;
    std::string reason;
    if (!lwDateFromTimestamp(left, &a, &reason) ||
        !lwDateFromTimestamp(right, &b, &reason)) {
        return false;
    }
    return a.year == b.year &&
           a.month == b.month &&
           a.day == b.day;
}

// [lw] 绘制顶部运营指标卡片。
void lwDrawKpiCard(HDC dc,
                   int left,
                   int top,
                   int right,
                   int bottom,
                   const wchar_t* title,
                   const std::wstring& value,
                   const std::wstring& detail)
{
    // [lw] 白色指标卡配细边框，数值使用深蓝色。
    HBRUSH background = CreateSolidBrush(RGB(255, 255, 255));
    RECT rect;
    SetRect(&rect, left, top, right, bottom);
    FillRect(dc, &rect, background);
    DeleteObject(background);
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(200, 210, 222));
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
    Rectangle(dc, left, top, right, bottom);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);

    RECT titleRect;
    SetRect(&titleRect, left + 12, top + 6, right - 12, top + 25);
    SetTextColor(dc, RGB(105, 118, 135));
    DrawTextW(dc, title, -1, &titleRect, DT_LEFT | DT_VCENTER);

    RECT valueRect;
    SetRect(&valueRect, left + 12, top + 23, right - 12, top + 48);
    SetTextColor(dc, RGB(22, 58, 96));
    DrawTextW(dc, value.c_str(), -1, &valueRect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT detailRect;
    SetRect(&detailRect, left + 12, top + 46, right - 12, bottom - 3);
    SetTextColor(dc, RGB(130, 140, 152));
    DrawTextW(dc, detail.c_str(), -1, &detailRect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

bool lwSlotRectangle(int capacity, int order, RECT* rectangle)
{
    // [lw] 绘制与鼠标命中共用同一套布局公式，窗口缩放后仍能准确点击。
    if (capacity < 1 || order < 0 || order >= capacity ||
        rectangle == NULL) {
        return false;
    }
    const int columns = capacity > 24 ? 5 : 4;
    const int rows = (capacity + columns - 1) / columns;
    const int gap = capacity > 24 ? 3 : 6;
    const int availableWidth = 708 - gap * (columns - 1);
    const int cellWidth = availableWidth / columns;
    const int availableHeight = 336 - gap * (rows > 1 ? rows - 1 : 0);
    int cellHeight = rows > 0 ? availableHeight / rows : 60;
    if (cellHeight > 74) cellHeight = 74;
    if (cellHeight < 10) cellHeight = 10;
    const int row = order / columns;
    const int column = order % columns;
    const int left = 38 + column * (cellWidth + gap);
    const int top = 170 + row * (cellHeight + gap);
    SetRect(rectangle, left, top, left + cellWidth, top + cellHeight);
    return true;
}

// [lw] 绘制一张车位卡片，包含车牌、停车时长和当前应收费用。
void lwDrawSlot(HDC dc, int left, int top, int right, int bottom,
                int position, const Vehicle* vehicle, bool topOccupied,
                bool hovered, TimeSeconds now)
{
    // [lw] 商业运营台用绿色表示占用、金色表示出口侧、蓝色表示可点击焦点。
    HBRUSH brush = CreateSolidBrush(
        hovered && vehicle != NULL
            ? RGB(218, 241, 252)
            : (vehicle != NULL ? RGB(226, 247, 233)
                               : RGB(240, 243, 247)));
    RECT rect;
    SetRect(&rect, left, top, right, bottom);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);

    HPEN pen = CreatePen(PS_SOLID,
                         hovered ? 3 : (topOccupied ? 3 : 1),
                         hovered ? RGB(22, 119, 180)
                                 : (topOccupied ? RGB(230, 145, 30)
                                                : RGB(178, 190, 203)));
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
    Rectangle(dc, left, top, right, bottom);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);

    std::wostringstream title;
    title << L"车位 " << position;
    if (hovered && vehicle != NULL) {
        title << L" · 点击离场";
    } else if (topOccupied) {
        title << L" · 出口侧";
    }
    RECT titleRect;
    SetRect(&titleRect, left + 6, top + 3, right - 6, top + 21);
    SetTextColor(dc, hovered && vehicle != NULL
                         ? RGB(10, 94, 148)
                         : (topOccupied ? RGB(170, 100, 15)
                                        : RGB(80, 96, 112)));
    DrawTextW(dc, title.str().c_str(), -1, &titleRect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (vehicle == NULL) {
        SetTextColor(dc, RGB(145, 155, 166));
        RECT emptyRect;
        SetRect(&emptyRect, left + 6, top + 20, right - 6, bottom - 3);
        DrawTextW(dc, L"空车位", -1, &emptyRect,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }

    const TimeSeconds elapsed =
        now >= vehicle->enterTime ? now - vehicle->enterTime : 0;
    const FeeBreakdown fee =
        lwCalculateBaseFee(elapsed, FeePolicy());
    const std::wstring plate = lwUtf8ToWide(vehicle->plate);
    const int height = bottom - top;

    SetTextColor(dc, RGB(20, 105, 58));
    if (height >= 62) {
        RECT plateRect;
        SetRect(&plateRect, left + 6, top + 18, right - 6, top + 42);
        DrawTextW(dc, plate.c_str(), -1, &plateRect,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        std::wstring detail = L"已停 " + lwDurationText(elapsed) +
            L" · ¥" + lwUtf8ToWide(lwFormatYuan(fee.feeCents));
        RECT detailRect;
        SetRect(&detailRect, left + 6, bottom - 21, right - 6, bottom - 3);
        SetTextColor(dc, RGB(55, 92, 76));
        DrawTextW(dc, detail.c_str(), -1, &detailRect,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else {
        RECT compactRect;
        SetRect(&compactRect, left + 4, top + 16, right - 4, bottom - 2);
        std::wstring compact = plate + L" " +
            lwDurationText(elapsed) + L" ¥" +
            lwUtf8ToWide(lwFormatYuan(fee.feeCents));
        DrawTextW(dc, compact.c_str(), -1, &compactRect,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

// [lw] 绘制整张停车场图形画面。
void lwPaintWindow(HDC target)
{
    // [lw] 双缓冲绘制，避免动画刷新闪烁。
    RECT client;
    GetClientRect(g_context.window, &client);
    HDC dc = CreateCompatibleDC(target);
    HBITMAP bitmap = CreateCompatibleBitmap(
        target, client.right - client.left, client.bottom - client.top);
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
    HBRUSH white = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(dc, &client, white);
    DeleteObject(white);
    if (g_context.font != NULL) {
        SelectObject(dc, g_context.font);
    }

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(20, 40, 65));
    RECT titleRect;
    SetRect(&titleRect, 24, 12, 1230, 42);
    DrawTextW(dc, L"云栖广场停车场 · 管理端",
              -1, &titleRect, DT_LEFT | DT_VCENTER);

    /*
     * [lw] 顶部运营指标：停车场容量、今日进出量、空车位和累计收费。
     * 指标直接从线程安全服务快照计算，动画期间仍显示真实业务数据。
     */
    ServiceSnapshot snapshot = g_context.service->lwSnapshot();
    LocalDateTime liveDateTime;
    std::string clockReason;
    const bool clockReady =
        lwConvertToLocalDateTime(snapshot.now,
                                 &liveDateTime,
                                 &clockReason);
    RECT statusRect;
    SetRect(&statusRect, 858, 12, 972, 42);
    SetTextColor(dc, RGB(20, 135, 84));
    DrawTextW(dc, L"● 营业中", -1, &statusRect,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    RECT clockRect;
    SetRect(&clockRect, 976, 12, 1242, 42);
    SetTextColor(dc, RGB(20, 52, 86));
    const std::wstring liveClock =
        clockReady
            ? L"实时时间  " +
                  lwUtf8ToWide(
                      lwFormatLocalDateTimeSeconds(liveDateTime))
            : std::wstring(L"实时时间  --");
    DrawTextW(dc, liveClock.c_str(), -1, &clockRect,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    int todayIn = 0;
    int todayOut = 0;
    MoneyCents totalRevenue = 0;
    for (std::size_t i = 0; i < snapshot.records.size(); ++i) {
        const ParkingRecord& record = snapshot.records[i];
        if (lwSameLocalDate(record.enterTime, snapshot.now)) {
            ++todayIn;
        }
        if (lwSameLocalDate(record.leaveTime, snapshot.now)) {
            ++todayOut;
        }
        totalRevenue += record.finalFeeCents;
    }
    for (std::size_t i = 0; i < snapshot.parked.size(); ++i) {
        if (lwSameLocalDate(snapshot.parked[i].enterTime,
                            snapshot.now)) {
            ++todayIn;
        }
    }
    for (std::size_t i = 0; i < snapshot.waiting.size(); ++i) {
        if (lwSameLocalDate(snapshot.waiting[i].queueTime,
                            snapshot.now)) {
            ++todayIn;
        }
    }
    const int occupied = static_cast<int>(snapshot.parked.size());
    const int emptySlots = snapshot.capacity - occupied;
    const int occupancyPercent =
        snapshot.capacity > 0
            ? occupied * 100 / snapshot.capacity
            : 0;

    lwDrawKpiCard(dc, 20, 50, 316, 120,
                  L"停车场信息",
                  L"云栖广场停车场",
                  L"总容量 " + lwIntText(snapshot.capacity) +
                      L" 辆 · 便道 10 辆");
    lwDrawKpiCard(dc, 327, 50, 623, 120,
                  L"今日进出量",
                  L"入场 " + lwIntText(todayIn) +
                      L" / 离场 " + lwIntText(todayOut),
                  L"今日实时车流");
    lwDrawKpiCard(dc, 634, 50, 838, 120,
                  L"空车位",
                  lwIntText(emptySlots) + L" 辆",
                  L"占用率 " + lwIntText(occupancyPercent) +
                      L"% · 便道 " +
                      lwIntText(static_cast<int>(snapshot.waiting.size())) +
                      L" 辆");
    lwDrawKpiCard(dc, 849, 50, 1260, 120,
                  L"累计总收费",
                  L"¥" + lwUtf8ToWide(lwFormatYuan(totalRevenue)),
                  L"会员优惠后实收 · 共 " +
                      lwIntText(static_cast<int>(snapshot.records.size())) +
                      L" 笔停车记录");

    // [lw] 左侧主停车区域。
    lwDrawPanel(dc, 20, 132, 748, 538, L"停车场车位（上方靠近出口）");
    const int capacity = g_context.displayState.capacity > 0
                             ? g_context.displayState.capacity
                             : snapshot.capacity;

    for (int order = 0; order < capacity; ++order) {
        const int position = capacity - order;
        RECT slot;
        if (!lwSlotRectangle(capacity, order, &slot)) {
            continue;
        }
        const Vehicle* vehicle = NULL;
        if (position <= static_cast<int>(g_context.displayState.parked.size())) {
            vehicle = &g_context.displayState.parked[position - 1];
        }
        const bool topOccupied =
            position == static_cast<int>(g_context.displayState.parked.size()) &&
            vehicle != NULL;
        lwDrawSlot(dc,
                   slot.left,
                   slot.top,
                   slot.right,
                   slot.bottom,
                   position,
                   vehicle,
                   topOccupied,
                   !g_context.animating &&
                       g_context.hoverPosition == position,
                   g_context.displayNow > 0
                       ? g_context.displayNow
                       : snapshot.now);
    }

    // [lw] 中间上方便道队列。
    lwDrawPanel(dc, 762, 132, 960, 350, L"便道队列（队头优先）");
    if (g_context.displayState.waiting.empty()) {
        RECT empty;
        SetRect(&empty, 780, 190, 945, 240);
        SetTextColor(dc, RGB(130, 140, 150));
        DrawTextW(dc, L"便道当前为空", -1, &empty,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else {
        for (std::size_t i = 0;
             i < g_context.displayState.waiting.size() && i < 10;
             ++i) {
            const int top = 172 + static_cast<int>(i) * 17;
            const Vehicle& waitingCar =
                g_context.displayState.waiting[i];
            const TimeSeconds cacheNow =
                g_context.displayNow > 0
                    ? g_context.displayNow
                    : snapshot.now;
            const TimeSeconds waited =
                cacheNow >= waitingCar.queueTime
                    ? cacheNow - waitingCar.queueTime
                    : 0;
            std::wostringstream line;
            line << (i + 1) << L". "
                 << lwUtf8ToWide(waitingCar.plate)
                 << L"  等" << lwDurationText(waited);
            RECT row;
            SetRect(&row, 778, top, 948, top + 17);
            const bool waitingHovered =
                !g_context.animating &&
                g_context.hoverWaitingIndex == static_cast<int>(i);
            if (waitingHovered) {
                HBRUSH focusBrush = CreateSolidBrush(RGB(229, 243, 252));
                FillRect(dc, &row, focusBrush);
                DeleteObject(focusBrush);
                FrameRect(dc,
                          &row,
                          reinterpret_cast<HBRUSH>(GetStockObject(
                              DKGRAY_BRUSH)));
            }
            SetTextColor(dc, waitingHovered
                                 ? RGB(10, 94, 148)
                                 : RGB(155, 105, 10));
            DrawTextW(dc, line.str().c_str(), -1, &row,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    }

    // [lw] 中间下方临时辅助栈。
    lwDrawPanel(dc, 762, 364, 960, 538, L"临时让路区（辅助栈）");
    if (g_context.displayState.temporary.empty()) {
        RECT empty;
        SetRect(&empty, 780, 430, 945, 478);
        SetTextColor(dc, RGB(130, 140, 150));
        DrawTextW(dc, L"当前没有让路车辆", -1, &empty,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else {
        std::wstring line;
        for (std::size_t i = 0;
             i < g_context.displayState.temporary.size();
             ++i) {
            if (i > 0) line += L"  ->  ";
            line += lwUtf8ToWide(g_context.displayState.temporary[i].plate);
        }
        RECT tempRect;
        SetRect(&tempRect, 778, 420, 948, 490);
        SetTextColor(dc, RGB(155, 45, 130));
        DrawTextW(dc, line.c_str(), -1, &tempRect,
                  DT_CENTER | DT_VCENTER | DT_WORDBREAK);
    }

    // [lw] 右侧显示桌面端操作说明。
    lwDrawPanel(dc, 974, 132, 1260, 538, L"操作说明");
    RECT helpRect;
    SetRect(&helpRect, 992, 176, 1242, 518);
    SetTextColor(dc, RGB(70, 88, 110));
    DrawTextW(dc,
              L"1. 输入车牌办理入场\n\n"
              L"2. 点击场内车辆办理离场\n\n"
              L"3. 点击便道车辆取消排队\n\n"
              L"4. 离场时选择会员免费时长，并填写星点抵扣\n\n"
              L"5. 点击保存立即落盘，正常退出时也会自动保存\n\n"
              L"6. 随机入场/离场按钮自动连续演示 5 辆",
              -1, &helpRect, DT_LEFT | DT_TOP | DT_WORDBREAK);

    // [lw] 当前动作提示。
    RECT actionRect;
    SetRect(&actionRect, 32, 510, 740, 534);
    SetTextColor(dc, RGB(190, 55, 45));
    DrawTextW(dc, lwUtf8ToWide(g_context.actionMessage).c_str(),
              -1, &actionRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    BitBlt(target,
           0,
           0,
           client.right - client.left,
           client.bottom - client.top,
           dc,
           0,
           0,
           SRCCOPY);
    SelectObject(dc, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

int lwHitParkedSlot(int x, int y)
{
    // [lw] 只命中当前画面上真正有车的车位，空车位不响应点击。
    const int capacity = g_context.displayState.capacity;
    POINT point;
    point.x = x;
    point.y = y;
    for (int order = 0; order < capacity; ++order) {
        RECT slot;
        if (!lwSlotRectangle(capacity, order, &slot)) continue;
        if (!PtInRect(&slot, point)) continue;
        const int position = capacity - order;
        return position <= static_cast<int>(
                              g_context.displayState.parked.size())
                   ? position
                   : -1;
    }
    return -1;
}

int lwHitWaitingRow(int x, int y)
{
    // [lw] 便道行与绘制坐标一致，点击任意可见行可取消该车排队。
    POINT point;
    point.x = x;
    point.y = y;
    const int count =
        static_cast<int>(g_context.displayState.waiting.size());
    for (int i = 0; i < count && i < 10; ++i) {
        const int top = 172 + i * 17;
        RECT row;
        SetRect(&row, 778, top, 948, top + 17);
        if (PtInRect(&row, point)) {
            return i;
        }
    }
    return -1;
}

void lwUpdateHover(int x, int y)
{
    // [lw] 动画期间不显示可点击状态；静态运营画面按命中结果切换高亮。
    int position = -1;
    int waitingIndex = -1;
    if (!g_context.animating && g_context.batchMode == BATCH_NONE) {
        position = lwHitParkedSlot(x, y);
        waitingIndex = lwHitWaitingRow(x, y);
    }
    if (position != g_context.hoverPosition ||
        waitingIndex != g_context.hoverWaitingIndex) {
        g_context.hoverPosition = position;
        g_context.hoverWaitingIndex = waitingIndex;
        InvalidateRect(g_context.window, NULL, FALSE);
    }
}

void lwHandleVisualizationClick(int x, int y)
{
    // [lw] 点击车辆卡片即可发起离场；确认框展示车牌、时长和当前基础应收。
    if (g_context.animating ||
        g_context.batchMode != BATCH_NONE) {
        lwAppendLog(L"请等待当前动画或随机演示结束。");
        return;
    }
    const int position = lwHitParkedSlot(x, y);
    if (position > 0 &&
        position <= static_cast<int>(
                        g_context.displayState.parked.size())) {
        const Vehicle vehicle =
            g_context.displayState.parked[position - 1];
        const TimeSeconds now =
            g_context.displayNow > 0
                ? g_context.displayNow
                : lwGetSystemTimeSeconds();
        const TimeSeconds elapsed =
            now >= vehicle.enterTime ? now - vehicle.enterTime : 0;
        const FeeBreakdown fee =
            lwCalculateBaseFee(elapsed, FeePolicy());
        std::wostringstream prompt;
        prompt << L"车辆：" << lwUtf8ToWide(vehicle.plate)
               << L"\n所在车位：" << position
               << L"\n已停时长：" << lwDurationText(elapsed)
               << L"\n当前基础应收：¥"
               << lwUtf8ToWide(lwFormatYuan(fee.feeCents))
               << L"\n\n确认办理离场并播放让路结算动画？";
        if (MessageBoxW(g_context.window,
                        prompt.str().c_str(),
                        L"确认车辆离场",
                        MB_YESNO | MB_ICONQUESTION |
                            MB_DEFBUTTON2) != IDYES) {
            return;
        }
        const bool useFree =
            SendMessageW(g_context.useFreeCheck,
                         BM_GETCHECK,
                         0,
                         0) == BST_CHECKED;
        const int pearlUnits =
            lwReadIntControl(g_context.pearlEdit, 0);
        SetWindowTextW(g_context.plateEdit,
                       lwUtf8ToWide(vehicle.plate).c_str());
        g_context.hoverPosition = -1;
        g_context.hoverWaitingIndex = -1;
        lwExecuteLeave(vehicle.plate,
                       useFree,
                       pearlUnits < 0 ? 0 : pearlUnits);
        return;
    }

    const int waitingIndex = lwHitWaitingRow(x, y);
    if (waitingIndex >= 0 &&
        waitingIndex <
            static_cast<int>(g_context.displayState.waiting.size())) {
        const Vehicle vehicle =
            g_context.displayState.waiting[waitingIndex];
        const std::wstring prompt =
            L"便道车辆：" + lwUtf8ToWide(vehicle.plate) +
            L"\n排队位次：" +
            lwIntText(waitingIndex + 1) +
            L"\n\n取消排队不收费，确认取消？";
        if (MessageBoxW(g_context.window,
                        prompt.c_str(),
                        L"确认取消排队",
                        MB_YESNO | MB_ICONQUESTION |
                            MB_DEFBUTTON2) != IDYES) {
            return;
        }
        g_context.hoverPosition = -1;
        g_context.hoverWaitingIndex = -1;
        lwExecuteLeave(vehicle.plate, false, 0);
    }
}

// [lw] 主窗口消息处理。
LRESULT CALLBACK lwWindowProc(HWND window,
                              UINT message,
                              WPARAM wParam,
                              LPARAM lParam)
{
    switch (message) {
    case WM_CREATE:
        g_context.window = window;
        g_context.font = CreateFontW(
            -16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
            L"Microsoft YaHei");
        lwCreateControls();
        lwRefreshDisplay(L"系统就绪 · 原创代码标识 lw");
        SetTimer(window, CLOCK_TIMER, 1000, NULL);
        return 0;
    case WM_ERASEBKGND:
        // [lw] WM_PAINT 会用完整双缓冲覆盖客户区，禁止系统先擦成白底。
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        lwPaintWindow(dc);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_TIMER:
        if (wParam == ANIMATION_TIMER && g_context.animating) {
            ++g_context.frameIndex;
            if (g_context.frameIndex >= g_context.frames.size()) {
                KillTimer(window, ANIMATION_TIMER);
                g_context.animating = false;
                ServiceSnapshot snapshot =
                    g_context.service->lwSnapshot();
                g_context.displayState =
                    lwVisualFromSnapshot(snapshot);
                g_context.displayNow = snapshot.now;
                if (g_context.batchMode != BATCH_NONE) {
                    if (g_context.batchRemaining > 0) {
                        PostMessageW(window,
                                     WM_RUN_NEXT_BATCH,
                                     0,
                                     0);
                    } else {
                        const std::wstring completed =
                            g_context.batchMode == BATCH_RANDOM_ARRIVE
                                ? L"随机入场 5 辆演示完成"
                                : L"随机离场 5 辆演示完成";
                        g_context.batchMode = BATCH_NONE;
                        lwRefreshDisplay(completed);
                        lwAppendLog(completed);
                    }
                }
            } else {
                g_context.displayState =
                    g_context.frames[g_context.frameIndex];
                g_context.actionMessage =
                    g_context.messages[g_context.frameIndex];
            }
            InvalidateRect(window, NULL, FALSE);
        } else if (wParam == CLOCK_TIMER) {
            if (!g_context.animating) {
                ServiceSnapshot snapshot =
                    g_context.service->lwSnapshot();
                g_context.displayState =
                    lwVisualFromSnapshot(snapshot);
                g_context.displayNow = snapshot.now;
            }
            InvalidateRect(window, NULL, FALSE);
        }
        return 0;
    case WM_RUN_NEXT_BATCH:
        lwRunNextBatchOperation();
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case ID_ARRIVE:
            lwActionArrive();
            return 0;
        case ID_LEAVE:
            lwActionLeave();
            return 0;
        case ID_RANDOM_ARRIVE:
            lwStartRandomBatch(BATCH_RANDOM_ARRIVE);
            return 0;
        case ID_RANDOM_LEAVE:
            lwStartRandomBatch(BATCH_RANDOM_LEAVE);
            return 0;
        case ID_REFRESH:
            g_context.animating = false;
            g_context.batchMode = BATCH_NONE;
            g_context.batchRemaining = 0;
            g_context.hoverPosition = -1;
            g_context.hoverWaitingIndex = -1;
            KillTimer(window, ANIMATION_TIMER);
            lwRefreshDisplay(L"已刷新当前状态");
            return 0;
        case ID_SAVE:
            lwActionSave();
            return 0;
        case ID_EXIT:
            DestroyWindow(window);
            return 0;
        case ID_ADD_MEMBER:
        case ID_BIND_PLATE:
        case ID_UNBIND_PLATE:
        case ID_ADJUST_PEARLS:
            lwActionMember(LOWORD(wParam));
            return 0;
        default:
            break;
        }
        break;
    case WM_MOUSEMOVE: {
        if (!g_context.trackingMouse) {
            TRACKMOUSEEVENT tracking;
            ZeroMemory(&tracking, sizeof(tracking));
            tracking.cbSize = sizeof(tracking);
            tracking.dwFlags = TME_LEAVE;
            tracking.hwndTrack = window;
            if (TrackMouseEvent(&tracking)) {
                g_context.trackingMouse = true;
            }
        }
        lwUpdateHover(static_cast<short>(LOWORD(lParam)),
                      static_cast<short>(HIWORD(lParam)));
        return 0;
    }
    case WM_MOUSELEAVE:
        g_context.trackingMouse = false;
        g_context.hoverPosition = -1;
        g_context.hoverWaitingIndex = -1;
        InvalidateRect(window, NULL, FALSE);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT &&
            (g_context.hoverPosition >= 0 ||
             g_context.hoverWaitingIndex >= 0)) {
            SetCursor(LoadCursor(NULL, IDC_HAND));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
        lwHandleVisualizationClick(
            static_cast<short>(LOWORD(lParam)),
            static_cast<short>(HIWORD(lParam)));
        return 0;
    case WM_DESTROY:
        KillTimer(window, CLOCK_TIMER);
        KillTimer(window, ANIMATION_TIMER);
        if (g_context.font != NULL) {
            DeleteObject(g_context.font);
            g_context.font = NULL;
        }
        if (g_context.service != NULL) {
            std::string reason;
            g_context.service->lwSave(&reason);
        }
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

int g_capacityChoice = 6;
bool g_capacityAccepted = false;
HWND g_capacityEdit = NULL;

// [lw] 启动时的停车场容量设置窗口。
LRESULT CALLBACK lwCapacityWindowProc(HWND window,
                                      UINT message,
                                      WPARAM wParam,
                                      LPARAM lParam)
{
    switch (message) {
    case WM_CREATE: {
        HWND label = CreateWindowW(
            L"STATIC",
            L"请输入停车场可容纳的车辆数量（1-100）：",
            WS_CHILD | WS_VISIBLE,
            26, 24, 360, 28,
            window, NULL, NULL, NULL);
        g_capacityEdit = CreateWindowExW(
            WS_EX_CLIENTEDGE,
            L"EDIT",
            L"18",
            WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_AUTOHSCROLL,
            26, 62, 350, 30,
            window, NULL, NULL, NULL);
        HWND button = CreateWindowW(
            L"BUTTON",
            L"进入运营中心",
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            126, 112, 150, 36,
            window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(1)),
            NULL,
            NULL);
        SendMessageW(label, WM_SETFONT,
                     reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
        SendMessageW(g_capacityEdit, WM_SETFONT,
                     reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
        SendMessageW(button, WM_SETFONT,
                     reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
        SetFocus(g_capacityEdit);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == 1) {
            const int length = GetWindowTextLengthW(g_capacityEdit);
            std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
            GetWindowTextW(g_capacityEdit, &text[0], length + 1);
            const int value = static_cast<int>(wcstol(text.c_str(), NULL, 10));
            if (value < 1 || value > 100) {
                MessageBoxW(window,
                            L"容量必须是 1 到 100 之间的整数。",
                            L"输入错误",
                            MB_OK | MB_ICONWARNING);
                SetFocus(g_capacityEdit);
                SendMessageW(g_capacityEdit, EM_SETSEL, 0, -1);
                return 0;
            }
            g_capacityChoice = value;
            g_capacityAccepted = true;
            DestroyWindow(window);
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

// [lw] 在主界面前读取用户设置的停车场容量。
bool lwAskParkingCapacity(HINSTANCE instance, int* capacity)
{
    WNDCLASSEXW windowClass;
    ZeroMemory(&windowClass, sizeof(windowClass));
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = lwCapacityWindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(NULL, IDC_ARROW);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(
        static_cast<INT_PTR>(COLOR_WINDOW + 1));
    windowClass.lpszClassName = L"ParkingCapacityWindow";
    RegisterClassExW(&windowClass);

    g_capacityAccepted = false;
    HWND window = CreateWindowExW(
        WS_EX_DLGMODALFRAME,
        windowClass.lpszClassName,
        L"云栖广场停车场 · 容量设置",
        WS_POPUP | WS_CAPTION | WS_SYSMENU,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        430,
        205,
        NULL,
        NULL,
        instance,
        NULL);
    if (window == NULL) {
        return false;
    }
    ShowWindow(window, SW_SHOW);
    UpdateWindow(window);

    MSG message;
    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (g_capacityAccepted) {
        *capacity = g_capacityChoice;
    }
    return g_capacityAccepted;
}

} // namespace

int WINAPI WinMain(HINSTANCE instance,
                   HINSTANCE previous,
                   LPSTR commandLine,
                   int showCommand)
{
    /*
     * [lw] 原创代码标识
     * 作者：lw（GitHub：LiIs-cloud）
     * 文件：停车场管理系统 Win32 图形界面主入口 gui_main.cpp
     *
     * 业务函数统一使用 lw 前缀并保留 [lw] 注释。本仓库公开仅供学习、研究和开源阅读参考，
     * 请勿删除署名或整份复制后作为本人成果、竞赛或商业成果提交。
     */
    // [lw] GUI使用独立服务实例和data目录。
    (void)previous;
    int capacity = 0;
    const std::string arguments(commandLine != NULL ? commandLine : "");
    const std::string capacityFlag = "--capacity=";
    const std::size_t capacityPosition = arguments.find(capacityFlag);
    if (capacityPosition != std::string::npos) {
        capacity = std::atoi(
            arguments.c_str() + capacityPosition + capacityFlag.size());
    }
    if (capacity < 1 || capacity > 100) {
        capacity = 18;
        if (!lwAskParkingCapacity(instance, &capacity)) {
            return 0;
        }
    }
    DataDirectoryLock instanceLock("data");
    if (!instanceLock.lwAcquired()) {
        MessageBoxW(NULL,
                    L"data 数据目录正被另一个程序实例使用，请先关闭已有窗口。",
                    L"云栖广场停车场",
                    MB_OK | MB_ICONWARNING);
        return 1;
    }
    std::auto_ptr<ParkingService> service(
        new ParkingService(capacity, "data"));
    std::string loadReason;
    if (!service->lwLoad(&loadReason)) {
        MessageBoxW(NULL,
                    (L"加载数据失败：" + lwUtf8ToWide(loadReason)).c_str(),
                    L"云栖广场停车场",
                    MB_OK | MB_ICONERROR);
        return 1;
    }

    g_context.service = service.get();

    WNDCLASSEXW windowClass;
    ZeroMemory(&windowClass, sizeof(windowClass));
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = lwWindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(NULL, IDC_ARROW);
    // [lw] 主窗口完全由双缓冲覆盖绘制，不设置背景刷，避免实时刷新闪烁。
    windowClass.hbrBackground = NULL;
    windowClass.lpszClassName = L"ParkingLotGuiWindow";
    if (!RegisterClassExW(&windowClass)) {
        MessageBoxW(NULL, L"窗口类注册失败。", L"错误", MB_OK);
        return 1;
    }

    HWND window = CreateWindowExW(
        0,
        windowClass.lpszClassName,
        L"云栖广场停车场 · 管理端（lw）",
        (WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX) | WS_CLIPCHILDREN,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        1280,
        900,
        NULL,
        NULL,
        instance,
        NULL);
    if (window == NULL) {
        MessageBoxW(NULL, L"主窗口创建失败。", L"错误", MB_OK);
        return 1;
    }
    ShowWindow(window, showCommand);
    UpdateWindow(window);

    MSG message;
    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}
