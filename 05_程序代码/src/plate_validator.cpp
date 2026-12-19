/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "plate_validator.h"

#include <vector>

namespace parking {

namespace {

// [lw] 仅对 ASCII 空白做首尾清理，不擅自改写车牌中间内容。
bool lwIsAsciiSpace(unsigned char ch)
{
    // [lw] 空格、制表符和换行都属于输入两端可忽略的字符。
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

/*
 * [lw] 严格解码 UTF-8。
 * 长度判断和省份简称比较都基于 Unicode 码点，而不是字节数。
 */
bool lwDecodeUtf8(const std::string& input,
                  std::vector<unsigned int>* codePoints,
                  std::string* reason)
{
    // [lw] 逐字节解析，任何截断、过长编码或无效续字节都直接拒绝。
    std::size_t index = 0;
    while (index < input.size()) {
        const unsigned char first =
            static_cast<unsigned char>(input[index]);
        unsigned int value = 0;
        std::size_t extra = 0;

        if (first <= 0x7F) {
            value = first;
            extra = 0;
        } else if (first >= 0xC2 && first <= 0xDF) {
            value = first & 0x1F;
            extra = 1;
        } else if (first >= 0xE0 && first <= 0xEF) {
            value = first & 0x0F;
            extra = 2;
        } else if (first >= 0xF0 && first <= 0xF4) {
            value = first & 0x07;
            extra = 3;
        } else {
            if (reason != NULL) {
                *reason = "plate contains invalid UTF-8 leading byte";
            }
            return false;
        }

        if (index + extra >= input.size()) {
            if (reason != NULL) {
                *reason = "plate contains truncated UTF-8 sequence";
            }
            return false;
        }

        for (std::size_t i = 1; i <= extra; ++i) {
            const unsigned char next =
                static_cast<unsigned char>(input[index + i]);
            if ((next & 0xC0) != 0x80) {
                if (reason != NULL) {
                    *reason = "plate contains invalid UTF-8 continuation byte";
                }
                return false;
            }
            value = (value << 6) | (next & 0x3F);
        }

        // [lw] 拒绝过长编码、代理区以及超过 Unicode 上界的码点。
        if ((extra == 1 && value < 0x80) ||
            (extra == 2 && value < 0x800) ||
            (extra == 3 && value < 0x10000) ||
            value > 0x10FFFF ||
            (value >= 0xD800 && value <= 0xDFFF)) {
            if (reason != NULL) {
                *reason = "plate contains invalid Unicode code point";
            }
            return false;
        }

        codePoints->push_back(value);
        index += extra + 1;
    }
    return true;
}

// [lw] 将已经规范化的码点重新编码为 UTF-8。
std::string lwEncodeUtf8(const std::vector<unsigned int>& codePoints)
{
    // [lw] 当前车牌只有汉字和 ASCII，仍使用完整 UTF-8 规则编码。
    std::string output;
    for (std::size_t i = 0; i < codePoints.size(); ++i) {
        const unsigned int value = codePoints[i];
        if (value <= 0x7F) {
            output.push_back(static_cast<char>(value));
        } else if (value <= 0x7FF) {
            output.push_back(static_cast<char>(0xC0 | (value >> 6)));
            output.push_back(static_cast<char>(0x80 | (value & 0x3F)));
        } else if (value <= 0xFFFF) {
            output.push_back(static_cast<char>(0xE0 | (value >> 12)));
            output.push_back(
                static_cast<char>(0x80 | ((value >> 6) & 0x3F)));
            output.push_back(static_cast<char>(0x80 | (value & 0x3F)));
        } else {
            output.push_back(static_cast<char>(0xF0 | (value >> 18)));
            output.push_back(
                static_cast<char>(0x80 | ((value >> 12) & 0x3F)));
            output.push_back(
                static_cast<char>(0x80 | ((value >> 6) & 0x3F)));
            output.push_back(static_cast<char>(0x80 | (value & 0x3F)));
        }
    }
    return output;
}

// [lw] 31 个省级行政区简称的 Unicode 码点。
bool lwIsProvinceAbbreviation(unsigned int codePoint)
{
    // [lw] 使用码点常量，避免源文件编码不同导致汉字比较失败。
    static const unsigned int provinces[] = {
        0x4EAC, 0x6D25, 0x6CAA, 0x6E1D, 0x5180, 0x8C6B, 0x4E91,
        0x8FBD, 0x9ED1, 0x6E58, 0x7696, 0x9C81, 0x65B0, 0x82CF,
        0x6D59, 0x8D63, 0x9102, 0x6842, 0x7518, 0x664B, 0x8499,
        0x9655, 0x5409, 0x95FD, 0x8D35, 0x7CA4, 0x9752, 0x85CF,
        0x5DDD, 0x5B81, 0x743C
    };
    const std::size_t count = sizeof(provinces) / sizeof(provinces[0]);
    for (std::size_t i = 0; i < count; ++i) {
        if (provinces[i] == codePoint) {
            return true;
        }
    }
    return false;
}

// [lw] 地区字母允许 A-Z，但排除容易与数字混淆的 I 和 O。
bool lwIsRegionLetter(unsigned int codePoint)
{
    // [lw] 校验收敛在独立函数中，普通号和新能源号共用。
    return codePoint >= 'A' && codePoint <= 'Z' &&
           codePoint != 'I' && codePoint != 'O';
}

// [lw] 判断地区字母是否出现在当前省份允许集合中。
bool lwRegionInSet(unsigned int region, const char* allowed)
{
    // [lw] 集合使用大写ASCII字母，逐个比较Unicode码点。
    for (std::size_t i = 0; allowed[i] != '\0'; ++i) {
        if (region == static_cast<unsigned int>(allowed[i])) {
            return true;
        }
    }
    return false;
}

// [lw] 全国省级简称到民用发牌机关字母的映射。
bool lwIsRegionAllowedForProvince(unsigned int province,
                                  unsigned int region)
{
    // [lw] 包含各地市代码和已启用的民用增补代码，警用O等专段不纳入。
    const char* allowed = NULL;
    switch (province) {
    case 0x4EAC: allowed = "ABCDEFGHJKLMNPQY"; break;   // 京
    case 0x6D25: allowed = "ABCDEFGHJKLMNPQR"; break;    // 津
    case 0x6CAA: allowed = "ABCDEFGHJKLMNPQR"; break;    // 沪
    case 0x6E1D: allowed = "ABCDEFGH"; break;            // 渝
    case 0x5180: allowed = "ABCDEFGHJKLMX"; break;       // 冀
    case 0x8C6B: allowed = "ABCDEFGHJKLMNPQRSUV"; break; // 豫
    case 0x4E91: allowed = "ABCDEFGHJKLMNPQRS"; break;   // 云
    case 0x8FBD: allowed = "ABCDEFGHJKLMNP"; break;      // 辽
    case 0x9ED1: allowed = "ABCDEFGHJKLMN"; break;       // 黑
    case 0x6E58: allowed = "ABCDEFGHJKLMNU"; break;      // 湘
    case 0x7696: allowed = "ABCDEFGHJKLMNPQRS"; break;   // 皖
    case 0x9C81: allowed = "ABCDEFGHJKLMNPQRSUVY"; break; // 鲁
    case 0x65B0: allowed = "ABCDEFGHJKLMNP"; break;      // 新
    case 0x82CF: allowed = "ABCDEFGHJKLMNU"; break;      // 苏
    case 0x6D59: allowed = "ABCDEFGHJKL"; break;         // 浙
    case 0x8D63: allowed = "ABCDEFGHJKLM"; break;        // 赣
    case 0x9102: allowed = "ABCDEFGHJKLMNPQRS"; break;   // 鄂
    case 0x6842: allowed = "ABCDEFGHJKLMNPQR"; break;    // 桂
    case 0x7518: allowed = "ABCDEFGHJKLMNP"; break;      // 甘
    case 0x664B: allowed = "ABCDEFGHJKLM"; break;        // 晋
    case 0x8499: allowed = "ABCDEFGHJKLM"; break;        // 蒙
    case 0x9655: allowed = "ABCDEFGHJKUV"; break;        // 陕
    case 0x5409: allowed = "ABCDEFGHJK"; break;          // 吉
    case 0x95FD: allowed = "ABCDEFGHJK"; break;          // 闽
    case 0x8D35: allowed = "ABCDEFGHJ"; break;           // 贵
    case 0x7CA4: allowed = "ABCDEFGHJKLMNPQRSTUVWXY"; break; // 粤
    case 0x9752: allowed = "ABCDEFGH"; break;            // 青
    case 0x85CF: allowed = "ABCDEFGH"; break;            // 藏
    case 0x5DDD: allowed = "ABCDEFGHJKLMNPQRSTUVW"; break;   // 川
    case 0x5B81: allowed = "ABCDE"; break;               // 宁
    case 0x743C: allowed = "ABCDE"; break;               // 琼
    default: break;
    }
    return allowed != NULL && lwRegionInSet(region, allowed);
}

// [lw] 序号位只允许数字和除 I、O 以外的大写字母。
bool lwIsSerialCharacter(unsigned int codePoint)
{
    // [lw] 与地区字母规则一致，减少易混淆字符。
    return (codePoint >= '0' && codePoint <= '9') ||
           lwIsRegionLetter(codePoint);
}

// [lw] 输入只能在两端出现空白，内部空白属于非法分隔符。
bool lwContainsForbiddenCharacter(const std::vector<unsigned int>& codePoints)
{
    // [lw] ASCII 控制字符和 DEL 一律不能进入规范化车牌。
    for (std::size_t i = 0; i < codePoints.size(); ++i) {
        const unsigned int value = codePoints[i];
        if (value <= 0x20 || value == 0x7F) {
            return true;
        }
    }
    return false;
}

} // namespace

PlateValidationResult::PlateValidationResult()
    : ok(false),
      kind(PLATE_KIND_UNKNOWN),
      normalized(),
      message()
{
    // [lw] 默认表示尚未通过校验。
}

PlateValidationResult lwValidatePlateUtf8(const std::string& input)
{
    PlateValidationResult result;

    /*
     * [lw] 第一步只去掉输入两端的 ASCII 空白。
     * 原始内部空格保留下来，由后续检查明确拒绝。
     */
    std::size_t begin = 0;
    std::size_t end = input.size();
    while (begin < end &&
           lwIsAsciiSpace(static_cast<unsigned char>(input[begin]))) {
        ++begin;
    }
    while (end > begin &&
           lwIsAsciiSpace(static_cast<unsigned char>(input[end - 1]))) {
        --end;
    }
    if (begin == end) {
        result.message = "plate must not be empty";
        return result;
    }

    const std::string trimmed = input.substr(begin, end - begin);
    std::vector<unsigned int> codePoints;
    std::string decodeReason;
    if (!lwDecodeUtf8(trimmed, &codePoints, &decodeReason)) {
        result.message = decodeReason;
        return result;
    }
    if (lwContainsForbiddenCharacter(codePoints)) {
        result.message = "plate must not contain internal spaces or control characters";
        return result;
    }

    // [lw] 省份简称必须是单个受支持汉字。
    if (codePoints.empty() ||
        !lwIsProvinceAbbreviation(codePoints[0])) {
        result.message = "unsupported province abbreviation";
        return result;
    }

    // [lw] 英文字母统一转成大写，其他非 ASCII 字符不允许出现在车牌中。
    for (std::size_t i = 1; i < codePoints.size(); ++i) {
        unsigned int value = codePoints[i];
        if (value >= 'a' && value <= 'z') {
            value -= ('a' - 'A');
            codePoints[i] = value;
        }
        if (value < 0x21 || value > 0x7E) {
            result.message = "plate contains unsupported non-ASCII character";
            return result;
        }
    }

    if (codePoints.size() < 2 ||
        !lwIsRegionLetter(codePoints[1]) ||
        !lwIsRegionAllowedForProvince(codePoints[0], codePoints[1])) {
        result.message = "invalid region letter";
        return result;
    }

    if (codePoints.size() == 7) {
        // [lw] 普通民用号牌：后面5位必须是数字或允许的字母。
        for (std::size_t i = 2; i < codePoints.size(); ++i) {
            if (!lwIsSerialCharacter(codePoints[i])) {
                result.message = "invalid character in ordinary plate";
                return result;
            }
        }
        result.kind = PLATE_KIND_NORMAL;
    } else if (codePoints.size() == 8) {
        /*
         * [lw] 小型新能源号牌：第3位固定为 D 或 F，
         * 后面5位使用与普通号牌相同的序号字符集。
         */
        if (codePoints[2] != 'D' && codePoints[2] != 'F') {
            result.message = "small new-energy plate must use D or F";
            return result;
        }
        for (std::size_t i = 3; i < codePoints.size(); ++i) {
            if (!lwIsSerialCharacter(codePoints[i])) {
                result.message = "invalid character in new-energy plate";
                return result;
            }
        }
        result.kind = PLATE_KIND_NEW_ENERGY_SMALL;
    } else {
        result.message = "plate length must be 7 or 8 characters";
        return result;
    }

    result.normalized = lwEncodeUtf8(codePoints);
    result.ok = true;
    result.message = "plate format is valid";
    return result;
}

} // namespace parking
