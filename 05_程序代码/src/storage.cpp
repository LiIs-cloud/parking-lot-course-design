/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "storage.h"
#include "plate_validator.h"

#include <cerrno>
#include <cstdio>
#include <fstream>
#include <sstream>

#if defined(_WIN32) || defined(_WIN64)
#include <direct.h>
#include <io.h>
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace parking {

namespace {

const char* const LW_DATA_FILES[] = {
    "config.dat", "parking.dat", "waiting.dat",
    "members.dat", "benefits.dat", "records.dat"
};

// [lw] 统一使用竖线分隔，车牌、会员编号和记录编号中不允许出现分隔符。
std::vector<std::string> lwSplit(const std::string& line, char delimiter)
{
    std::vector<std::string> fields;
    std::size_t start = 0;
    while (true) {
        const std::size_t position = line.find(delimiter, start);
        if (position == std::string::npos) {
            fields.push_back(line.substr(start));
            break;
        }
        fields.push_back(line.substr(start, position - start));
        start = position + 1;
    }
    return fields;
}

// [lw] 把整数文本完整解析为long long，并拒绝尾随垃圾字符。
bool lwParseLongLong(const std::string& text, TimeSeconds* value)
{
    if (text.empty() || value == NULL) {
        return false;
    }
    std::istringstream stream(text);
    TimeSeconds parsed = 0;
    stream >> parsed;
    if (stream.fail()) {
        return false;
    }
    char extra = 0;
    if (stream >> extra) {
        return false;
    }
    *value = parsed;
    return true;
}

// [lw] 解析int字段，先按64位整数检查范围。
bool lwParseInt(const std::string& text, int* value)
{
    TimeSeconds parsed = 0;
    if (!lwParseLongLong(text, &parsed) || value == NULL) {
        return false;
    }
    if (parsed < static_cast<TimeSeconds>(-2147483647) ||
        parsed > static_cast<TimeSeconds>(2147483647)) {
        return false;
    }
    *value = static_cast<int>(parsed);
    return true;
}

// [lw] 读取一个文件的非空行，并区分“不存在”和“存在但打不开”。
bool lwReadLines(const std::string& path,
                 std::vector<std::string>* lines,
                 bool* exists,
                 std::string* reason)
{
    lines->clear();
    *exists = false;
    std::ifstream input(path.c_str(), std::ios::in | std::ios::binary);
    if (!input) {
        return true;
    }
    *exists = true;
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line[line.size() - 1] == '\r') {
            line.erase(line.size() - 1);
        }
        if (!line.empty()) {
            lines->push_back(line);
        }
    }
    if (input.bad()) {
        if (reason != NULL) {
            *reason = "failed while reading " + path;
        }
        return false;
    }
    return true;
}

// [lw] 所有数据文件使用V1作为第一行版本标识。
bool lwCheckHeader(const std::vector<std::string>& lines,
                   const std::string& path,
                   std::string* reason)
{
    if (lines.empty() || lines[0] != "V1") {
        if (reason != NULL) {
            *reason = "unsupported or missing file header in " + path;
        }
        return false;
    }
    return true;
}

// [lw] 创建单层数据目录；目录已存在不算错误。
bool lwEnsureDirectory(const std::string& directory, std::string* reason)
{
    if (directory.empty() || directory == ".") {
        return true;
    }
    int result = 0;
#if defined(_WIN32) || defined(_WIN64)
    result = _mkdir(directory.c_str());
    if (result != 0 && errno == EEXIST) {
        const DWORD attributes = GetFileAttributesA(directory.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES &&
            (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            return true;
        }
    }
#else
    result = mkdir(directory.c_str(), 0755);
    if (result != 0 && errno == EEXIST) {
        struct stat information;
        if (stat(directory.c_str(), &information) == 0 &&
            S_ISDIR(information.st_mode)) {
            return true;
        }
    }
#endif
    if (result == 0) {
        return true;
    }
    if (reason != NULL) {
        *reason = "failed to create data directory: " + directory;
    }
    return false;
}

bool lwDirectoryExists(const std::string& path)
{
    // [lw] 文件系统对象必须是目录，防止同名普通文件被误当数据目录。
#if defined(_WIN32) || defined(_WIN64)
    const DWORD attributes = GetFileAttributesA(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    struct stat information;
    return stat(path.c_str(), &information) == 0 &&
           S_ISDIR(information.st_mode);
#endif
}

// [lw] 拼接数据目录与文件名。
std::string lwJoinPath(const std::string& directory,
                       const std::string& fileName)
{
    if (directory.empty() || directory == ".") {
        return fileName;
    }
    const char last = directory[directory.size() - 1];
    if (last == '/' || last == '\\') {
        return directory + fileName;
    }
#if defined(_WIN32) || defined(_WIN64)
    return directory + "\\" + fileName;
#else
    return directory + "/" + fileName;
#endif
}

bool lwWriteCompleteFile(const std::string& path,
                         const std::string& content,
                         std::string* reason)
{
    // [lw] 完整写入、刷新到磁盘并关闭后，才认为该代文件准备成功。
    std::FILE* output = std::fopen(path.c_str(), "wb");
    if (output == NULL) {
        if (reason != NULL) {
            *reason = "cannot open file: " + path;
        }
        return false;
    }
    const bool written =
        content.empty() ||
        std::fwrite(content.data(), 1, content.size(), output) ==
            content.size();
    if (!written || std::fflush(output) != 0) {
        if (reason != NULL) {
            *reason = "failed to write file: " + path;
        }
        std::fclose(output);
        std::remove(path.c_str());
        return false;
    }
#if defined(_WIN32) || defined(_WIN64)
    const int syncResult = _commit(_fileno(output));
#else
    const int syncResult = fsync(fileno(output));
#endif
    if (syncResult != 0) {
        if (reason != NULL) {
            *reason = "failed to flush file to disk: " + path;
        }
        std::fclose(output);
        std::remove(path.c_str());
        return false;
    }
    if (std::fclose(output) != 0) {
        if (reason != NULL) {
            *reason = "failed to close file: " + path;
        }
        std::remove(path.c_str());
        return false;
    }
    return true;
}

bool lwRemoveGeneration(const std::string& directory)
{
    // [lw] 只删除由本模块管理的固定六个文件，不触碰目录中的其他内容。
    if (!lwDirectoryExists(directory)) {
        return true;
    }
    for (std::size_t i = 0; i < 6; ++i) {
        std::remove(lwJoinPath(directory, LW_DATA_FILES[i]).c_str());
    }
#if defined(_WIN32) || defined(_WIN64)
    return _rmdir(directory.c_str()) == 0;
#else
    return rmdir(directory.c_str()) == 0;
#endif
}

bool lwCommitGeneration(const std::string& dataDirectory,
                        const std::vector<std::string>& contents,
                        std::string* reason)
{
    // [lw] 六类文件先完整写进 transaction，再用目录改名一次切换整代数据。
    if (contents.size() != 6) {
        if (reason != NULL) {
            *reason = "internal error: incomplete data generation";
        }
        return false;
    }
    if (!lwEnsureDirectory(dataDirectory, reason)) {
        return false;
    }
    const std::string transaction =
        lwJoinPath(dataDirectory, "transaction");
    const std::string current = lwJoinPath(dataDirectory, "current");
    const std::string previous = lwJoinPath(dataDirectory, "previous");

    if (lwDirectoryExists(transaction) &&
        !lwRemoveGeneration(transaction)) {
        if (reason != NULL) {
            *reason = "cannot clean interrupted transaction directory";
        }
        return false;
    }
    if (!lwEnsureDirectory(transaction, reason)) {
        return false;
    }
    for (std::size_t i = 0; i < 6; ++i) {
        if (!lwWriteCompleteFile(lwJoinPath(transaction, LW_DATA_FILES[i]),
                                 contents[i],
                                 reason)) {
            lwRemoveGeneration(transaction);
            return false;
        }
    }

    const bool hadCurrent = lwDirectoryExists(current);
    if (hadCurrent) {
        if (lwDirectoryExists(previous) &&
            !lwRemoveGeneration(previous)) {
            if (reason != NULL) {
                *reason = "cannot replace previous backup generation";
            }
            lwRemoveGeneration(transaction);
            return false;
        }
        if (std::rename(current.c_str(), previous.c_str()) != 0) {
            if (reason != NULL) {
                *reason = "cannot rotate current generation to previous";
            }
            lwRemoveGeneration(transaction);
            return false;
        }
    }

    if (std::rename(transaction.c_str(), current.c_str()) != 0) {
        if (hadCurrent) {
            std::rename(previous.c_str(), current.c_str());
        }
        lwRemoveGeneration(transaction);
        if (reason != NULL) {
            *reason = "cannot activate new data generation";
        }
        return false;
    }
    return true;
}

// [lw] 解析config.dat并确认收费参数与代码基线一致。
bool lwValidateConfig(const std::vector<std::string>& lines,
                      std::string* reason)
{
    if (!lwCheckHeader(lines, "config.dat", reason)) {
        return false;
    }
    FeePolicy expected;
    bool sawFee = false;
    for (std::size_t i = 1; i < lines.size(); ++i) {
        const std::vector<std::string> fields = lwSplit(lines[i], '|');
        if (fields.size() == 2 && fields[0] == "parkingCapacity") {
            int capacity = 0;
            if (!lwParseInt(fields[1], &capacity) ||
                capacity < 1 || capacity > 100) {
                if (reason != NULL) {
                    *reason = "saved parking capacity is invalid";
                }
                return false;
            }
        } else if (fields.size() == 6 && fields[0] == "fee") {
            FeePolicy saved;
            int price = 0;
            int cap = 0;
            if (!lwParseLongLong(fields[1], &saved.freeSeconds) ||
                !lwParseLongLong(fields[2], &saved.unitSeconds) ||
                !lwParseInt(fields[3], &price) ||
                !lwParseInt(fields[4], &cap) ||
                !lwParseLongLong(fields[5], &saved.cycleSeconds)) {
                if (reason != NULL) {
                    *reason = "saved fee settings are malformed";
                }
                return false;
            }
            saved.unitPriceCents = price;
            saved.capCents = cap;
            if (saved.freeSeconds != expected.freeSeconds ||
                saved.unitSeconds != expected.unitSeconds ||
                saved.unitPriceCents != expected.unitPriceCents ||
                saved.capCents != expected.capCents ||
                saved.cycleSeconds != expected.cycleSeconds) {
                if (reason != NULL) {
                    *reason = "saved fee settings differ from project rule v1.0";
                }
                return false;
            }
            sawFee = true;
        } else {
            if (reason != NULL) {
                *reason = "unknown or malformed config.dat line";
            }
            return false;
        }
    }
    if (!sawFee) {
        if (reason != NULL) {
            *reason = "config.dat does not contain fee settings";
        }
        return false;
    }
    return true;
}

} // namespace

ParkingRecord::ParkingRecord()
    : recordId(),
      plate(),
      memberId(),
      enterTime(NO_TIME),
      leaveTime(NO_TIME),
      parkingSeconds(0),
      baseFeeCents(0),
      freeMinutesApplied(0),
      feeAfterFreeTimeCents(0),
      pearlsUsed(0),
      pearlDiscountCents(0),
      finalFeeCents(0),
      memberApplied(false),
      settlementDate()
{
    // [lw] 默认记录没有有效时间和费用。
}

TextDataStore::TextDataStore(const std::string& directory)
    : directory_(directory)
{
    // [lw] 数据目录在第一次保存时自动创建。
}

const std::string& TextDataStore::directory() const
{
    // [lw] 返回数据目录，便于界面提示实际保存位置。
    return directory_;
}

bool TextDataStore::lwSave(
    const ParkingManager& parking,
    const MembershipManager& membership,
    const std::vector<ParkingRecord>& records,
    std::string* reason) const
{
    // [lw] 先把六类数据全部序列化，再由目录事务统一提交。
    std::vector<std::string> contents;
    contents.reserve(6);

    const FeePolicy policy;
    std::ostringstream config;
    config << "V1\n"
           << "parkingCapacity|" << parking.capacity() << "\n"
           << "fee|" << policy.freeSeconds
           << '|' << policy.unitSeconds
           << '|' << policy.unitPriceCents
           << '|' << policy.capCents
           << '|' << policy.cycleSeconds << "\n";
    contents.push_back(config.str());

    // [lw] 停车场按栈底到栈顶保存。
    std::ostringstream parkingText;
    parkingText << "V1\n";
    const SeqStack& park = parking.park();
    for (int i = 0; i < park.size(); ++i) {
        Vehicle vehicle;
        park.findFromBottom(i, &vehicle);
        parkingText << vehicle.plate << '|'
                    << vehicle.queueTime << '|'
                    << vehicle.enterTime << "\n";
    }
    contents.push_back(parkingText.str());

    // [lw] 便道按队头到队尾保存，恢复时不需要保存front/rear下标。
    std::ostringstream waitingText;
    waitingText << "V1\n";
    const WaitingQueue& waiting = parking.waiting();
    for (int i = 0; i < waiting.size(); ++i) {
        Vehicle vehicle;
        waiting.atFromFront(i, &vehicle);
        waitingText << vehicle.plate << '|'
                    << vehicle.queueTime << "\n";
    }
    contents.push_back(waitingText.str());

    std::ostringstream membersText;
    membersText << "V1\n";
    const std::vector<Member>& members = membership.lwMembers();
    for (std::size_t i = 0; i < members.size(); ++i) {
        membersText << members[i].id << '|'
                    << static_cast<int>(members[i].level) << '|'
                    << static_cast<int>(members[i].status) << '|'
                    << members[i].pearls << '|';
        for (std::size_t j = 0;
             j < members[i].boundPlates.size();
             ++j) {
            if (j > 0) {
                membersText << ',';
            }
            membersText << members[i].boundPlates[j];
        }
        membersText << "\n";
    }
    contents.push_back(membersText.str());

    std::ostringstream benefitsText;
    benefitsText << "V1\n";
    const std::vector<BenefitRecord>& benefits =
        membership.lwBenefitRecords();
    for (std::size_t i = 0; i < benefits.size(); ++i) {
        benefitsText << benefits[i].memberId << '|'
                     << benefits[i].plate << '|'
                     << benefits[i].date.year << '|'
                     << benefits[i].date.month << '|'
                     << benefits[i].date.day << '|'
                     << benefits[i].freeMinutes << '|'
                     << benefits[i].pearlsUsed << '|'
                     << benefits[i].pearlDiscountCents << "\n";
    }
    contents.push_back(benefitsText.str());

    std::ostringstream recordsText;
    recordsText << "V1\n";
    for (std::size_t i = 0; i < records.size(); ++i) {
        const ParkingRecord& record = records[i];
        recordsText << record.recordId << '|'
                    << record.plate << '|'
                    << record.memberId << '|'
                    << record.enterTime << '|'
                    << record.leaveTime << '|'
                    << record.parkingSeconds << '|'
                    << record.baseFeeCents << '|'
                    << record.freeMinutesApplied << '|'
                    << record.feeAfterFreeTimeCents << '|'
                    << record.pearlsUsed << '|'
                    << record.pearlDiscountCents << '|'
                    << record.finalFeeCents << '|'
                    << (record.memberApplied ? 1 : 0) << '|'
                    << record.settlementDate.year << '|'
                    << record.settlementDate.month << '|'
                    << record.settlementDate.day << "\n";
    }
    contents.push_back(recordsText.str());
    return lwCommitGeneration(directory_, contents, reason);
}

bool TextDataStore::lwLoad(
    ParkingManager& parking,
    MembershipManager& membership,
    std::vector<ParkingRecord>& records,
    std::string* reason) const
{
    const std::string current = lwJoinPath(directory_, "current");
    const std::string previous = lwJoinPath(directory_, "previous");
    std::string localReason;
    if (reason == NULL) {
        reason = &localReason;
    }

    if (lwDirectoryExists(current)) {
        std::string currentReason;
        if (lwLoadFromDirectory(current,
                                true,
                                parking,
                                membership,
                                records,
                                &currentReason)) {
            return true;
        }
        if (!lwDirectoryExists(previous)) {
            *reason = "current generation invalid: " + currentReason;
            return false;
        }
        std::string previousReason;
        if (!lwLoadFromDirectory(previous,
                                 true,
                                 parking,
                                 membership,
                                 records,
                                 &previousReason)) {
            *reason = "current generation invalid: " + currentReason +
                      "; previous generation invalid: " + previousReason;
            return false;
        }
        // [lw] 自动回退上一代后，把上一代提升为 current，保证下次启动一致。
        if (lwRemoveGeneration(current)) {
            std::rename(previous.c_str(), current.c_str());
        }
        return true;
    }

    if (lwDirectoryExists(previous)) {
        std::string previousReason;
        if (!lwLoadFromDirectory(previous,
                                 true,
                                 parking,
                                 membership,
                                 records,
                                 &previousReason)) {
            *reason = "previous generation invalid: " + previousReason;
            return false;
        }
        std::rename(previous.c_str(), current.c_str());
        return true;
    }

    // [lw] 没有代目录时兼容早期直接放在 data 根目录的六文件布局。
    return lwLoadFromDirectory(directory_,
                               false,
                               parking,
                               membership,
                               records,
                               reason);
}

bool TextDataStore::lwLoadFromDirectory(
    const std::string& sourceDirectory,
    bool requireComplete,
    ParkingManager& parking,
    MembershipManager& membership,
    std::vector<ParkingRecord>& records,
    std::string* reason) const
{
    // [lw] 所有文件先解析到临时对象，全部成功后一次性替换调用者状态。
    if (requireComplete) {
        for (std::size_t i = 0; i < 6; ++i) {
            const std::string path =
                lwJoinPath(sourceDirectory, LW_DATA_FILES[i]);
            std::ifstream probe(path.c_str(),
                                std::ios::in | std::ios::binary);
            if (!probe) {
                if (reason != NULL) {
                    *reason = "incomplete data generation, missing " + path;
                }
                return false;
            }
        }
    }
    std::vector<std::string> lines;
    bool exists = false;

    const std::string configPath =
        lwJoinPath(sourceDirectory, "config.dat");
    if (!lwReadLines(configPath, &lines, &exists, reason)) {
        return false;
    }
    if (exists && !lwValidateConfig(lines, reason)) {
        return false;
    }

    std::vector<Vehicle> parked;
    const std::string parkingPath =
        lwJoinPath(sourceDirectory, "parking.dat");
    if (!lwReadLines(parkingPath, &lines, &exists, reason)) {
        return false;
    }
    if (exists) {
        if (!lwCheckHeader(lines, parkingPath, reason)) {
            return false;
        }
        for (std::size_t i = 1; i < lines.size(); ++i) {
            const std::vector<std::string> fields = lwSplit(lines[i], '|');
            Vehicle vehicle;
            if (fields.size() != 3 ||
                !lwParseLongLong(fields[1], &vehicle.queueTime) ||
                !lwParseLongLong(fields[2], &vehicle.enterTime)) {
                if (reason != NULL) {
                    *reason = "malformed parking record line";
                }
                return false;
            }
            vehicle.plate = fields[0];
            parked.push_back(vehicle);
        }
    }

    std::vector<Vehicle> waitingVehicles;
    const std::string waitingPath =
        lwJoinPath(sourceDirectory, "waiting.dat");
    if (!lwReadLines(waitingPath, &lines, &exists, reason)) {
        return false;
    }
    if (exists) {
        if (!lwCheckHeader(lines, waitingPath, reason)) {
            return false;
        }
        for (std::size_t i = 1; i < lines.size(); ++i) {
            const std::vector<std::string> fields = lwSplit(lines[i], '|');
            Vehicle vehicle;
            if (fields.size() != 2 ||
                !lwParseLongLong(fields[1], &vehicle.queueTime)) {
                if (reason != NULL) {
                    *reason = "malformed waiting record line";
                }
                return false;
            }
            vehicle.plate = fields[0];
            vehicle.enterTime = NO_TIME;
            waitingVehicles.push_back(vehicle);
        }
    }

    MembershipManager loadedMembership;
    const std::string membersPath =
        lwJoinPath(sourceDirectory, "members.dat");
    if (!lwReadLines(membersPath, &lines, &exists, reason)) {
        return false;
    }
    if (exists) {
        if (!lwCheckHeader(lines, membersPath, reason)) {
            return false;
        }
        for (std::size_t i = 1; i < lines.size(); ++i) {
            const std::vector<std::string> fields = lwSplit(lines[i], '|');
            Member member;
            int level = 0;
            int status = 0;
            if (fields.size() != 5 ||
                !lwParseInt(fields[1], &level) ||
                !lwParseInt(fields[2], &status) ||
                !lwParseInt(fields[3], &member.pearls)) {
                if (reason != NULL) {
                    *reason = "malformed member record line";
                }
                return false;
            }
            member.id = fields[0];
            member.level = static_cast<MemberLevel>(level);
            member.status = static_cast<MemberStatus>(status);
            if (!fields[4].empty()) {
                member.boundPlates = lwSplit(fields[4], ',');
            }
            std::string importReason;
            if (!loadedMembership.lwImportMember(member, &importReason)) {
                if (reason != NULL) {
                    *reason = "invalid member record: " + importReason;
                }
                return false;
            }
        }
    }

    const std::string benefitsPath =
        lwJoinPath(sourceDirectory, "benefits.dat");
    if (!lwReadLines(benefitsPath, &lines, &exists, reason)) {
        return false;
    }
    if (exists) {
        if (!lwCheckHeader(lines, benefitsPath, reason)) {
            return false;
        }
        for (std::size_t i = 1; i < lines.size(); ++i) {
            const std::vector<std::string> fields = lwSplit(lines[i], '|');
            BenefitRecord record;
            int discount = 0;
            if (fields.size() != 8 ||
                !lwParseInt(fields[2], &record.date.year) ||
                !lwParseInt(fields[3], &record.date.month) ||
                !lwParseInt(fields[4], &record.date.day) ||
                !lwParseInt(fields[5], &record.freeMinutes) ||
                !lwParseInt(fields[6], &record.pearlsUsed) ||
                !lwParseInt(fields[7], &discount)) {
                if (reason != NULL) {
                    *reason = "malformed benefit record line";
                }
                return false;
            }
            record.memberId = fields[0];
            record.plate = fields[1];
            record.pearlDiscountCents = discount;
            std::string importReason;
            if (!loadedMembership.lwImportBenefit(record, &importReason)) {
                if (reason != NULL) {
                    *reason = "invalid benefit record: " + importReason;
                }
                return false;
            }
        }
    }

    std::vector<ParkingRecord> loadedRecords;
    const std::string recordsPath =
        lwJoinPath(sourceDirectory, "records.dat");
    if (!lwReadLines(recordsPath, &lines, &exists, reason)) {
        return false;
    }
    if (exists) {
        if (!lwCheckHeader(lines, recordsPath, reason)) {
            return false;
        }
        for (std::size_t i = 1; i < lines.size(); ++i) {
            const std::vector<std::string> fields = lwSplit(lines[i], '|');
            ParkingRecord record;
            int baseFee = 0;
            int feeAfterFree = 0;
            int pearlDiscount = 0;
            int finalFee = 0;
            int memberApplied = 0;
            if (fields.size() != 16 ||
                !lwParseLongLong(fields[3], &record.enterTime) ||
                !lwParseLongLong(fields[4], &record.leaveTime) ||
                !lwParseLongLong(fields[5], &record.parkingSeconds) ||
                !lwParseInt(fields[6], &baseFee) ||
                !lwParseInt(fields[7], &record.freeMinutesApplied) ||
                !lwParseInt(fields[8], &feeAfterFree) ||
                !lwParseInt(fields[9], &record.pearlsUsed) ||
                !lwParseInt(fields[10], &pearlDiscount) ||
                !lwParseInt(fields[11], &finalFee) ||
                !lwParseInt(fields[12], &memberApplied) ||
                !lwParseInt(fields[13], &record.settlementDate.year) ||
                !lwParseInt(fields[14], &record.settlementDate.month) ||
                !lwParseInt(fields[15], &record.settlementDate.day) ||
                (memberApplied != 0 && memberApplied != 1) ||
                !lwIsValidCalendarDate(record.settlementDate) ||
                record.enterTime < 0 ||
                record.leaveTime < record.enterTime ||
                record.parkingSeconds < 0) {
                if (reason != NULL) {
                    *reason = "malformed parking history line";
                }
                return false;
            }
            record.recordId = fields[0];
            record.plate = fields[1];
            record.memberId = fields[2];
            record.baseFeeCents = baseFee;
            record.feeAfterFreeTimeCents = feeAfterFree;
            record.pearlDiscountCents = pearlDiscount;
            record.finalFeeCents = finalFee;
            record.memberApplied = memberApplied == 1;
            loadedRecords.push_back(record);
        }
    }

    std::string restoreReason;
    if (!parking.lwRestoreState(parked,
                                waitingVehicles,
                                &restoreReason)) {
        if (reason != NULL) {
            *reason = restoreReason;
        }
        return false;
    }
    membership = loadedMembership;
    records.swap(loadedRecords);
    return true;
}

} // namespace parking
