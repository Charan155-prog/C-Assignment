#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <unordered_map>
#include <atomic>


// Represents the current monitoring status of a process.
enum class ProcessStatus
{
    Running,
    Inaccessible,
    Exited
};


// Stores information about an individual process.
struct ProcessInfo
{
    // Basic process information.
    std::wstring processName;
    std::uint32_t processId = 0;
    std::uint32_t threadCount = 0;

    // CPU utilization percentage.
    double cpuUsage = 0.0;

    // Physical memory consumption.
    double memoryUsageMiB = 0.0;
    double memoryUsagePercent = 0.0;

    // Indicates whether performance readings are available.
    bool cpuUsageAvailable = false;
    bool memoryUsageAvailable = false;
    bool memoryPercentAvailable = false;

    // Identifies a particular instance of a process.
    std::uint64_t creationTime = 0;

    // Current monitoring status.
    ProcessStatus status = ProcessStatus::Running;
};


// PID alone is not a stable identity: Windows can reuse it after exit.
inline bool IsSameProcessInstance(const ProcessInfo& a, const ProcessInfo& b)
{
    return a.processId == b.processId && a.creationTime != 0 &&
        a.creationTime == b.creationTime;
}

inline bool IsReusedProcessId(const ProcessInfo& previous, const ProcessInfo& current)
{
    return previous.processId == current.processId &&
        previous.creationTime != 0 && current.creationTime != 0 &&
        previous.creationTime != current.creationTime;
}

// Handles individual process performance monitoring.
class ProcessMonitor
{
public:

    // Retrieves the latest process information.
    bool GetProcesses(
        std::vector<ProcessInfo>& processes,
        const std::atomic<bool>* stopRequested = nullptr
    );

private:

    // Stores the previous CPU reading of a process.
    struct PreviousCpuSample
    {
        std::uint64_t totalCpuTime = 0;
        std::uint64_t timestamp = 0;
        std::uint64_t creationTime = 0;

        std::uint32_t processorCount = 0;
    };

    // Enumerates basic process information.
    bool EnumerateProcesses(
        std::vector<ProcessInfo>& processes
    );

    // Retrieves individual CPU and memory information.
    void ReadProcessPerformance(
        ProcessInfo& process,
        std::uint64_t totalPhysicalMemory,
        std::uint32_t processorCount
    );

    // Detects processes that have terminated.
    void DetectExitedProcesses(
        std::vector<ProcessInfo>& processes
    );

    // Stores previous CPU readings using PID as the key.
    std::unordered_map<
        std::uint32_t,
        PreviousCpuSample
    > m_previousCpuSamples;

    // Stores processes from the previous successful cycle.
    std::unordered_map<
        std::uint32_t,
        ProcessInfo
    > m_previousProcesses;
};

