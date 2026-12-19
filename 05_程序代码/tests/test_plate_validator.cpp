/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "plate_validator.h"

#include <iostream>
#include <string>

using namespace parking;

static int failures = 0;

// [lw] 源文件使用 UTF-8，十六进制字节可以避免不同编译器解释中文字面量。
static const char* LW_SU = "\xE8\x8B\x8F"; // 苏
static const char* LW_JING = "\xE4\xBA\xAC"; // 京
static const char* LW_ZHONG = "\xE4\xB8\xAD"; // 中，不属于省份简称
static const char* LW_YUE = "\xE7\xB2\xA4"; // 粤

// [lw] 测试失败时打印断言表达式和行号。
static void lwCheck(bool condition, const char* expression, int line)
{
    // [lw] 任一失败都会使 main 返回 1。
    if (!condition) {
        std::cerr << "FAIL line " << line << ": "
                  << expression << std::endl;
        ++failures;
    }
}

#define LW_CHECK(expression) lwCheck((expression), #expression, __LINE__)

static void testOrdinaryPlateAndNormalization()
{
    // [lw] 普通号牌应接受大小写混合输入，并统一保存为大写。
    PlateValidationResult lower =
        lwValidatePlateUtf8(std::string(LW_SU) + "a12345");
    LW_CHECK(lower.ok);
    LW_CHECK(lower.kind == PLATE_KIND_NORMAL);
    LW_CHECK(lower.normalized == std::string(LW_SU) + "A12345");

    // [lw] 两端空白可清理，最终得到同一个规范化车牌。
    PlateValidationResult spaced =
        lwValidatePlateUtf8(std::string("  ") + LW_JING + "A12345 \t");
    LW_CHECK(spaced.ok);
    LW_CHECK(spaced.normalized == std::string(LW_JING) + "A12345");

    // [lw] 江苏增补代号苏U属于合法民用号段。
    LW_CHECK(lwValidatePlateUtf8(std::string(LW_SU) + "U12345").ok);
    LW_CHECK(lwValidatePlateUtf8(std::string(LW_YUE) + "B12345").ok);
}

static void testNewEnergyPlate()
{
    // [lw] 小型新能源号牌为8个字符，第三位是 D 或 F。
    PlateValidationResult pureElectric =
        lwValidatePlateUtf8(std::string(LW_SU) + "AD12345");
    LW_CHECK(pureElectric.ok);
    LW_CHECK(pureElectric.kind == PLATE_KIND_NEW_ENERGY_SMALL);

    PlateValidationResult hybrid =
        lwValidatePlateUtf8(std::string(LW_SU) + "AF12345");
    LW_CHECK(hybrid.ok);
    LW_CHECK(hybrid.kind == PLATE_KIND_NEW_ENERGY_SMALL);
}

static void testInvalidPlates()
{
    // [lw] 逐类覆盖空输入、省份、长度、空格、易混淆字符和新能源标记错误。
    LW_CHECK(!lwValidatePlateUtf8("").ok);
    LW_CHECK(!lwValidatePlateUtf8("   ").ok);
    LW_CHECK(!lwValidatePlateUtf8(std::string(LW_ZHONG) + "A12345").ok);
    LW_CHECK(!lwValidatePlateUtf8(std::string(LW_SU) + "A1234").ok);
    LW_CHECK(!lwValidatePlateUtf8(std::string(LW_SU) + "I12345").ok);
    LW_CHECK(!lwValidatePlateUtf8(std::string(LW_SU) + "A12O45").ok);
    LW_CHECK(!lwValidatePlateUtf8(std::string(LW_SU) + "A 1234").ok);
    LW_CHECK(!lwValidatePlateUtf8(std::string(LW_SU) + "AA12345").ok);
    // [lw] 江苏没有苏P民用号段，必须拒绝网络误传号段。
    LW_CHECK(!lwValidatePlateUtf8(std::string(LW_SU) + "P11111").ok);
    LW_CHECK(!lwValidatePlateUtf8(std::string(LW_SU) + "O12345").ok);
    LW_CHECK(!lwValidatePlateUtf8(std::string(LW_JING) + "Z12345").ok);
    LW_CHECK(!lwValidatePlateUtf8(std::string(LW_YUE) + "O12345").ok);
}

int main()
{
    // [lw] 每个测试函数独立验证一组规则。
    testOrdinaryPlateAndNormalization();
    testNewEnergyPlate();
    testInvalidPlates();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed." << std::endl;
        return 1;
    }

    std::cout << "All plate validator tests passed." << std::endl;
    return 0;
}
