/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#ifndef PARKING_PLATE_VALIDATOR_H
#define PARKING_PLATE_VALIDATOR_H

#include <string>

namespace parking {

// [lw] 当前项目只支持普通民用号牌和小型新能源号牌。
enum PlateKind {
    PLATE_KIND_UNKNOWN,
    PLATE_KIND_NORMAL,
    PLATE_KIND_NEW_ENERGY_SMALL
};

/*
 * [lw] 车牌校验结果。
 *
 * normalized 是 UTF-8 字符串：去除了首尾空格，并把英文字母转为大写。
 * 停车核心统一保存 normalized，避免同一车牌因大小写不同被重复登记。
 */
struct PlateValidationResult {
    bool ok;
    PlateKind kind;
    std::string normalized;
    std::string message;

    PlateValidationResult();
};

/*
 * [lw] 校验并规范化 UTF-8 车牌。
 *
 * 普通号牌共 7 个 Unicode 字符，小型新能源号牌共 8 个 Unicode 字符。
 * 不能直接使用 std::string::size() 判断长度，因为一个汉字在 UTF-8 中占 3 字节。
 */
PlateValidationResult lwValidatePlateUtf8(const std::string& input);

} // namespace parking

#endif
