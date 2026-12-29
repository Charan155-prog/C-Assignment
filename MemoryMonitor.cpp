#include "pch.h"
#include "MemoryMonitor.h"


// Retrieves the current physical memory information.
bool MemoryMonitor::GetMemoryUsage(MemoryInfo& memoryInfo)
{
    // Initialize the output structure.
    memoryInfo = {};

    // Create and initialize the Windows memory structure.
    MEMORYSTATUSEX memoryStatus = {};

    // Specify the size of the structure.
    memoryStatus.dwLength = sizeof(memoryStatus);

    // Retrieve the current system memory information.
    if (!GlobalMemoryStatusEx(&memoryStatus))
    {
        return false;
    }

    // Validate the physical memory values.
    if (memoryStatus.ullTotalPhys == 0 ||
        memoryStatus.ullAvailPhys >
        memoryStatus.ullTotalPhys)
    {
        return false;
    }

    // Retrieve the total physical memory in bytes.
    ULONGLONG totalBytes =
        memoryStatus.ullTotalPhys;

    // Retrieve the available physical memory in bytes.
    ULONGLONG availableBytes =
        memoryStatus.ullAvailPhys;

    // Calculate the currently used physical memory.
    ULONGLONG usedBytes =
        totalBytes - availableBytes;

    // Number of bytes in one GiB.
    constexpr double BYTES_PER_GIB =
        1024.0 * 1024.0 * 1024.0;

    // Convert total memory from bytes to GiB.
    memoryInfo.totalMemoryGiB =
        static_cast<double>(totalBytes) /
        BYTES_PER_GIB;

    // Convert used memory from bytes to GiB.
    memoryInfo.usedMemoryGiB =
        static_cast<double>(usedBytes) /
        BYTES_PER_GIB;

    // Convert available memory from bytes to GiB.
    memoryInfo.availableMemoryGiB =
        static_cast<double>(availableBytes) /
        BYTES_PER_GIB;

    // Calculate the current memory utilization percentage.
    memoryInfo.utilization =
        (static_cast<double>(usedBytes) /
            static_cast<double>(totalBytes)) * 100.0;

    m_displayStatistics.AddSample(memoryInfo.utilization);
    m_sessionStatistics.AddSample(memoryInfo.utilization);

    return true;
}


// Dashboard statistics cover the interval since its last reset.
double MemoryMonitor::GetMinimumUsage() const
{
    return m_displayStatistics.GetStatistics().minimumUsage;
}

double MemoryMonitor::GetMaximumUsage() const
{
    return m_displayStatistics.GetStatistics().maximumUsage;
}

double MemoryMonitor::GetAverageUsage() const
{
    return m_displayStatistics.GetStatistics().averageUsage;
}

bool MemoryMonitor::HasSamples() const
{
    return GetSampleCount() > 0;
}

unsigned long long MemoryMonitor::GetSampleCount() const
{
    return m_displayStatistics.GetStatistics().sampleCount;
}

StatisticsInfo MemoryMonitor::GetSessionStatistics() const
{
    return m_sessionStatistics.GetStatistics();
}

void MemoryMonitor::ResetStatistics()
{
    m_displayStatistics.Reset();
}
