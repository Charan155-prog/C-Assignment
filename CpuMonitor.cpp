
#include "pch.h"
#include "CpuMonitor.h"

// Converts FILETIME into a single 64-bit integer.
// FILETIME contains two 32-bit values: high and low.
static ULONGLONG ConvertFileTimeToUInt64(const FILETIME& time)
{
    ULONGLONG highPart = static_cast<ULONGLONG>(
        time.dwHighDateTime);

    ULONGLONG lowPart = static_cast<ULONGLONG>(
        time.dwLowDateTime);

    return (highPart << 32) | lowPart;
}


// Constructor: initializes all CPU monitoring variables.
CpuMonitor::CpuMonitor()
{
    m_previousIdleTime = 0;
    m_previousKernelTime = 0;
    m_previousUserTime = 0;

    m_isFirstReading = true;
}


// Reads CPU times and calculates current utilization.
bool CpuMonitor::GetCpuUsage(double& cpuUsage)
{
    cpuUsage = 0.0;

    FILETIME idleTime;
    FILETIME kernelTime;
    FILETIME userTime;

    // Read the current system CPU times.
    if (!GetSystemTimes(&idleTime, &kernelTime, &userTime))
    {
        return false;
    }

    // Convert FILETIME values into 64-bit integers.
    ULONGLONG currentIdleTime =
        ConvertFileTimeToUInt64(idleTime);

    ULONGLONG currentKernelTime =
        ConvertFileTimeToUInt64(kernelTime);

    ULONGLONG currentUserTime =
        ConvertFileTimeToUInt64(userTime);


    // The first reading establishes the baseline.
    if (m_isFirstReading)
    {
        m_previousIdleTime = currentIdleTime;
        m_previousKernelTime = currentKernelTime;
        m_previousUserTime = currentUserTime;

        m_isFirstReading = false;

        return false;
    }


    // Check whether the cumulative counters have reset.
    if (currentIdleTime < m_previousIdleTime ||
        currentKernelTime < m_previousKernelTime ||
        currentUserTime < m_previousUserTime)
    {
        m_previousIdleTime = currentIdleTime;
        m_previousKernelTime = currentKernelTime;
        m_previousUserTime = currentUserTime;

        return false;
    }


    // Calculate the difference between consecutive readings.
    ULONGLONG idleDifference =
        currentIdleTime - m_previousIdleTime;

    ULONGLONG kernelDifference =
        currentKernelTime - m_previousKernelTime;

    ULONGLONG userDifference =
        currentUserTime - m_previousUserTime;


    // Kernel time already includes idle time.
    ULONGLONG totalDifference =
        kernelDifference + userDifference;


    // Update previous readings for the next calculation.
    m_previousIdleTime = currentIdleTime;
    m_previousKernelTime = currentKernelTime;
    m_previousUserTime = currentUserTime;


    // Avoid division by zero and invalid idle-time readings.
    if (totalDifference == 0 ||
        idleDifference > totalDifference)
    {
        return false;
    }


    // Calculate CPU utilization percentage.
    cpuUsage =
        (static_cast<double>(totalDifference - idleDifference)
            / static_cast<double>(totalDifference)) * 100.0;


    m_displayStatistics.AddSample(cpuUsage);
    m_sessionStatistics.AddSample(cpuUsage);

    return true;
}


// Dashboard statistics cover the interval since its last reset.
double CpuMonitor::GetMinimumUsage() const
{
    return m_displayStatistics.GetStatistics().minimumUsage;
}

double CpuMonitor::GetMaximumUsage() const
{
    return m_displayStatistics.GetStatistics().maximumUsage;
}

double CpuMonitor::GetAverageUsage() const
{
    return m_displayStatistics.GetStatistics().averageUsage;
}

bool CpuMonitor::HasSamples() const
{
    return GetSampleCount() > 0;
}

unsigned long long CpuMonitor::GetSampleCount() const
{
    return m_displayStatistics.GetStatistics().sampleCount;
}

StatisticsInfo CpuMonitor::GetSessionStatistics() const
{
    return m_sessionStatistics.GetStatistics();
}

void CpuMonitor::ResetStatistics()
{
    m_displayStatistics.Reset();
}
