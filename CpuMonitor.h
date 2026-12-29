
#pragma once

#include <Windows.h>
#include "PerformanceStatistics.h"

// Handles CPU utilization monitoring and statistics.
class CpuMonitor
{
public:

    // Constructor: initializes CPU monitoring variables.
    CpuMonitor();

    // Reads CPU times and calculates the current CPU utilization.
    // Returns true when a valid CPU usage reading is available.
    bool GetCpuUsage(double& cpuUsage);

    // Returns the minimum recorded CPU utilization.
    double GetMinimumUsage() const;

    // Returns the maximum recorded CPU utilization.
    double GetMaximumUsage() const;

    // Returns the average recorded CPU utilization.
    double GetAverageUsage() const;

    // Indicates whether at least one valid reading is available.
    bool HasSamples() const;
    unsigned long long GetSampleCount() const;
    StatisticsInfo GetSessionStatistics() const;

    // Resets the recorded CPU statistics.
    void ResetStatistics();

private:

    // Stores the previous CPU time readings.
    ULONGLONG m_previousIdleTime;
    ULONGLONG m_previousKernelTime;
    ULONGLONG m_previousUserTime;

    // Indicates whether the first CPU reading has been captured.
    bool m_isFirstReading;

    // Dashboard values can be reset without losing full-session statistics.
    PerformanceStatistics m_displayStatistics;
    PerformanceStatistics m_sessionStatistics;
};
