#pragma once

#include <Windows.h>
#include "PerformanceStatistics.h"


// Stores the current physical memory information.
struct MemoryInfo
{
    double totalMemoryGiB;
    double usedMemoryGiB;
    double availableMemoryGiB;
    double utilization;
};


// Handles physical memory monitoring and statistics.
class MemoryMonitor
{
public:

    // Constructor.
    MemoryMonitor() = default;

    // Retrieves the current system memory information.
    bool GetMemoryUsage(MemoryInfo& memoryInfo);

    // Returns the minimum recorded memory utilization.
    double GetMinimumUsage() const;

    // Returns the maximum recorded memory utilization.
    double GetMaximumUsage() const;

    // Returns the average recorded memory utilization.
    double GetAverageUsage() const;

    // Indicates whether valid samples are available.
    bool HasSamples() const;
    unsigned long long GetSampleCount() const;
    StatisticsInfo GetSessionStatistics() const;

    // Resets the recorded memory statistics.
    void ResetStatistics();

private:

    // Dashboard values can be reset without losing full-session statistics.
    PerformanceStatistics m_displayStatistics;
    PerformanceStatistics m_sessionStatistics;
};
