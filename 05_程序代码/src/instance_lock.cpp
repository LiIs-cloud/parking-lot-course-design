/*
 * Author: lw
 * Project: Parking Lot Management System
 */
#include "instance_lock.h"

#if defined(_WIN32) || defined(_WIN64)
#include <windows.h>
#endif

#include <sstream>

namespace parking {

DataDirectoryLock::DataDirectoryLock(const std::string& directory)
    : handle_(NULL),
      acquired_(false)
{
#if defined(_WIN32) || defined(_WIN64)
    // [lw] 把数据目录转换成绝对路径并计算稳定哈希，得到同目录共享的互斥量名。
    char fullPath[4096];
    const DWORD length =
        GetFullPathNameA(directory.c_str(),
                         static_cast<DWORD>(sizeof(fullPath)),
                         fullPath,
                         NULL);
    std::string normalized =
        length > 0 && length < sizeof(fullPath)
            ? std::string(fullPath, length)
            : directory;
    for (std::size_t i = 0; i < normalized.size(); ++i) {
        if (normalized[i] >= 'A' && normalized[i] <= 'Z') {
            normalized[i] = static_cast<char>(normalized[i] - 'A' + 'a');
        }
        if (normalized[i] == '/') {
            normalized[i] = '\\';
        }
    }
    unsigned long hashValue = 2166136261UL;
    for (std::size_t i = 0; i < normalized.size(); ++i) {
        hashValue ^= static_cast<unsigned char>(normalized[i]);
        hashValue *= 16777619UL;
    }
    std::ostringstream name;
    name << "Local\\LwParkingData_" << std::hex << hashValue;

    HANDLE mutexHandle = CreateMutexA(NULL, FALSE, name.str().c_str());
    if (mutexHandle == NULL) {
        return;
    }
    const DWORD waitResult = WaitForSingleObject(mutexHandle, 0);
    if (waitResult == WAIT_OBJECT_0 || waitResult == WAIT_ABANDONED) {
        handle_ = reinterpret_cast<void*>(mutexHandle);
        acquired_ = true;
    } else {
        CloseHandle(mutexHandle);
    }
#else
    // [lw] 非 Windows 仅用于核心单测；正式桌面程序为 Win32 单实例。
    (void)directory;
    acquired_ = true;
#endif
}

DataDirectoryLock::~DataDirectoryLock()
{
#if defined(_WIN32) || defined(_WIN64)
    // [lw] 正常退出时释放所有权，进程异常终止则由系统标记为 abandoned。
    if (handle_ != NULL) {
        ReleaseMutex(reinterpret_cast<HANDLE>(handle_));
        CloseHandle(reinterpret_cast<HANDLE>(handle_));
    }
#endif
}

bool DataDirectoryLock::lwAcquired() const
{
    // [lw] 调用者必须确认为 true 后才能读取或修改数据。
    return acquired_;
}

} // namespace parking
