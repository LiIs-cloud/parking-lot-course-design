/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#ifndef PARKING_INSTANCE_LOCK_H
#define PARKING_INSTANCE_LOCK_H

#include <string>

namespace parking {

/*
 * [lw] 同一数据目录的单实例锁。
 *
 * 控制台与 Win32 版本根据规范化后的数据目录生成同名系统互斥量，
 * 防止两个进程同时修改同一份文件。
 */
class DataDirectoryLock {
public:
    explicit DataDirectoryLock(const std::string& directory);
    ~DataDirectoryLock();

    bool lwAcquired() const;

private:
    DataDirectoryLock(const DataDirectoryLock&);
    DataDirectoryLock& operator=(const DataDirectoryLock&);

    void* handle_;
    bool acquired_;
};

} // namespace parking

#endif
