#include "pch.h"
#include "ProcessMonitor.h"
#include "ScopedHandle.h"

#include <TlHelp32.h>
#include <Psapi.h>

// Link the Windows Process Status API library.
#pragma comment(lib, "Psapi.lib")


// Converts a Windows FILETIME into a 64-bit integer.
static std::uint64_t ConvertFileTimeToUInt64(
    const FILETIME& fileTime)
{
    std::uint64_t highPart =
        static_cast<std::uint64_t>(
            fileTime.dwHighDateTime
        );

    std::uint64_t lowPart =
        static_cast<std::uint64_t>(
            fileTime.dwLowDateTime
        );

    return (highPart << 32) | lowPart;
}


// Coordinates the complete process monitoring cycle.
bool ProcessMonitor::GetProcesses(
    std::vector<ProcessInfo>& processes,
    const std::atomic<bool>* stopRequested)
{
    if (stopRequested && stopRequested->load())
        return false;

    // Store the new readings separately until
    // process enumeration succeeds.
    std::vector<ProcessInfo> currentProcesses;

    if (!EnumerateProcesses(currentProcesses))
    {
        return false;
    }

    // Retrieve total usable physical memory.
    MEMORYSTATUSEX memoryStatus = {};

    memoryStatus.dwLength =
        sizeof(memoryStatus);

    std::uint64_t totalPhysicalMemory = 0;

    if (GlobalMemoryStatusEx(&memoryStatus))
    {
        totalPhysicalMemory =
            memoryStatus.ullTotalPhys;
    }

    // Retrieve the total number of logical processors.
    std::uint32_t processorCount =
        GetActiveProcessorCount(
            ALL_PROCESSOR_GROUPS
        );

    // Retrieve performance information for every process.
    for (ProcessInfo& process : currentProcesses)
    {
        // Cooperatively cancel between process queries during shutdown.
        if (stopRequested && stopRequested->load())
            return false;

        ReadProcessPerformance(
            process,
            totalPhysicalMemory,
            processorCount
        );
    }

    if (stopRequested && stopRequested->load())
        return false;

    // Detect processes missing from the latest snapshot.
    DetectExitedProcesses(currentProcesses);

    // Replace the caller's process list.
    processes.swap(currentProcesses);

    return true;
}


// Enumerates basic information about running processes.
bool ProcessMonitor::EnumerateProcesses(
    std::vector<ProcessInfo>& processes)
{
    processes.clear();

    // Capture a snapshot of running processes.
    HANDLE snapshotHandle =
        CreateToolhelp32Snapshot(
            TH32CS_SNAPPROCESS,
            0
        );

    // Validate the snapshot handle.
    if (snapshotHandle == INVALID_HANDLE_VALUE)
    {
        return false;
    }

    ScopedHandle snapshotOwner(snapshotHandle);

    // Initialize the process entry structure.
    PROCESSENTRY32W processEntry = {};

    processEntry.dwSize =
        sizeof(processEntry);

    // Retrieve the first process.
    if (!Process32FirstW(
        snapshotHandle,
        &processEntry))
    {


        return false;
    }

    // Enumerate all processes in the snapshot.
    do
    {
        ProcessInfo process;

        // Store basic process information.
        process.processName =
            processEntry.szExeFile;

        process.processId =
            processEntry.th32ProcessID;

        process.threadCount =
            processEntry.cntThreads;

        process.status =
            ProcessStatus::Running;

        processes.push_back(process);

    } while (
        Process32NextW(
            snapshotHandle,
            &processEntry
        )
    );

    // Check whether enumeration ended normally.
    DWORD enumerationError = GetLastError();

    // The scoped owner releases the snapshot on every return.


    if (enumerationError != ERROR_NO_MORE_FILES)
    {
        processes.clear();

        return false;
    }

    return true;
}


// Retrieves performance information for one process.
void ProcessMonitor::ReadProcessPerformance(
    ProcessInfo& process,
    std::uint64_t totalPhysicalMemory,
    std::uint32_t processorCount)
{
    // Request only the permissions required for monitoring.
    HANDLE processHandle = OpenProcess(
        PROCESS_QUERY_INFORMATION |
        PROCESS_VM_READ,
        FALSE,
        process.processId
    );

    if (processHandle == nullptr)
    {
        processHandle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,
            FALSE, process.processId);
    }

    // Handle processes that cannot be accessed.
    if (processHandle == nullptr)
    {
        process.status =
            ProcessStatus::Inaccessible;

        // Discard the previous CPU baseline.
        m_previousCpuSamples.erase(
            process.processId
        );

        return;
    }

    ScopedHandle processOwner(processHandle);

    // Check whether the process has already terminated.
    DWORD processExitCode = STILL_ACTIVE;
    const BOOL exitCodeAvailable = GetExitCodeProcess(processHandle, &processExitCode);
    if (exitCodeAvailable &&
        processExitCode != STILL_ACTIVE)
    {
        process.status = ProcessStatus::Exited;

        m_previousCpuSamples.erase(
            process.processId
        );


        return;
    }

    // Handle an unexpected process status query failure.
    if (!exitCodeAvailable)
    {
        process.status =
            ProcessStatus::Inaccessible;

        m_previousCpuSamples.erase(
            process.processId
        );


        return;
    }


    // --------------------------------------------------
    // 1. PROCESS CPU UTILIZATION
    // --------------------------------------------------

    FILETIME creationTime = {};
    FILETIME exitTime = {};
    FILETIME kernelTime = {};
    FILETIME userTime = {};

    // Retrieve cumulative process CPU times.
    BOOL cpuTimeResult = GetProcessTimes(
        processHandle,
        &creationTime,
        &exitTime,
        &kernelTime,
        &userTime
    );

    // Record the actual CPU sampling timestamp.
    std::uint64_t currentTimestamp =
        GetTickCount64();

    if (cpuTimeResult)
    {
        // Identify the current process instance.
        process.creationTime =
            ConvertFileTimeToUInt64(creationTime);

        // Combine kernel and user CPU time.
        std::uint64_t currentCpuTime =
            ConvertFileTimeToUInt64(kernelTime) +
            ConvertFileTimeToUInt64(userTime);

        // Find the previous reading associated with this PID.
        auto previousSample =
            m_previousCpuSamples.find(
                process.processId
            );

        // Calculate utilization if a previous sample exists.
        if (previousSample !=
            m_previousCpuSamples.end())
        {
            const PreviousCpuSample& previous =
                previousSample->second;

            // Validate that the samples belong to
            // the same process instance.
            if (previous.creationTime ==
                    process.creationTime &&
                currentCpuTime >=
                    previous.totalCpuTime &&
                currentTimestamp >
                    previous.timestamp &&
                processorCount > 0 &&
                processorCount ==
                    previous.processorCount)
            {
                // Calculate CPU time difference.
                std::uint64_t cpuDifference =
                    currentCpuTime -
                    previous.totalCpuTime;

                // Calculate elapsed wall-clock time.
                std::uint64_t elapsedMilliseconds =
                    currentTimestamp -
                    previous.timestamp;

                // Convert elapsed milliseconds
                // into 100-nanosecond units.
                double elapsedTime =
                    static_cast<double>(
                        elapsedMilliseconds
                    ) * 10000.0;

                // Calculate total system CPU capacity
                // available during the interval.
                double totalCpuCapacity =
                    elapsedTime *
                    processorCount;

                // Calculate normalized process utilization.
                process.cpuUsage =
                    (static_cast<double>(
                        cpuDifference
                    ) / totalCpuCapacity) * 100.0;

                // Restrict the displayed percentage
                // to its expected range.
                if (process.cpuUsage > 100.0)
                {
                    process.cpuUsage = 100.0;
                }

                process.cpuUsageAvailable = true;
            }
        }

        // Store the current reading for the next cycle.
        PreviousCpuSample newSample;

        newSample.totalCpuTime =
            currentCpuTime;

        newSample.timestamp =
            currentTimestamp;

        newSample.creationTime =
            process.creationTime;

        newSample.processorCount =
            processorCount;

        m_previousCpuSamples[
            process.processId
        ] = newSample;
    }
    else
    {
        // CPU information could not be retrieved.
        process.status =
            ProcessStatus::Inaccessible;

        m_previousCpuSamples.erase(
            process.processId
        );
    }


    // --------------------------------------------------
    // 2. PROCESS MEMORY UTILIZATION
    // --------------------------------------------------

    PROCESS_MEMORY_COUNTERS memoryCounters = {};

    memoryCounters.cb =
        sizeof(memoryCounters);

    // Retrieve the process working set.
    if (GetProcessMemoryInfo(
        processHandle,
        &memoryCounters,
        sizeof(memoryCounters)))
    {
        // Working set represents currently resident
        // physical memory, measured in bytes.
        std::uint64_t workingSetBytes =
            memoryCounters.WorkingSetSize;

        // Conversion constant for bytes to MiB.
        constexpr double BYTES_PER_MIB =
            1024.0 * 1024.0;

        // Calculate memory consumption in MiB.
        process.memoryUsageMiB =
            static_cast<double>(
                workingSetBytes
            ) / BYTES_PER_MIB;

        process.memoryUsageAvailable = true;

        // Calculate the percentage of usable physical RAM.
        if (totalPhysicalMemory > 0)
        {
            process.memoryUsagePercent =
                (static_cast<double>(
                    workingSetBytes
                ) /
                static_cast<double>(
                    totalPhysicalMemory
                )) * 100.0;

            process.memoryPercentAvailable = true;
        }
    }
    else
    {
        // Memory information could not be retrieved.
        process.status =
            ProcessStatus::Inaccessible;
    }


    // --------------------------------------------------
    // 3. FINAL PROCESS STATUS VALIDATION
    // --------------------------------------------------

    // A process may terminate while we are reading it.
    DWORD finalExitCode = STILL_ACTIVE;
    const BOOL finalExitCodeAvailable = GetExitCodeProcess(processHandle, &finalExitCode);
    if (finalExitCodeAvailable &&
        finalExitCode != STILL_ACTIVE)
    {
        process.status = ProcessStatus::Exited;

        // Performance readings are no longer current.
        process.cpuUsageAvailable = false;
        process.memoryUsageAvailable = false;
        process.memoryPercentAvailable = false;

        m_previousCpuSamples.erase(
            process.processId
        );
    }
    else if (!finalExitCodeAvailable)
    {
        process.status =
            ProcessStatus::Inaccessible;
    }

    // ScopedHandle releases the process handle automatically.
}


// Detects processes that disappeared between snapshots.
void ProcessMonitor::DetectExitedProcesses(
    std::vector<ProcessInfo>& processes)
{
    // Store the processes found in the current cycle.
    std::unordered_map<
        std::uint32_t,
        ProcessInfo
    > currentProcesses;

    // Collect exited entries separately.
    std::vector<ProcessInfo> exitedProcesses;

    // Build a map of currently detected processes.
    for (const ProcessInfo& process : processes)
    {
        // Do not retain processes already known to have exited.
        if (process.status != ProcessStatus::Exited)
        {
            currentProcesses[process.processId] = process;
        }
    }

    // Compare the previous process list with the current list.
    for (const auto& previousEntry :
        m_previousProcesses)
    {
        std::uint32_t previousPid =
            previousEntry.first;

        const ProcessInfo& previousProcess =
            previousEntry.second;

        // Find the PID in the current process map.
        auto currentEntry =
            currentProcesses.find(previousPid);

        // Also detect a known PID that now belongs to a different process.
        const bool disappeared = currentEntry == currentProcesses.end();
        const bool reused = !disappeared &&
            IsReusedProcessId(previousProcess, currentEntry->second);
        if (disappeared || reused)
        {
            // Remove the outdated CPU sample.
            if (disappeared)
                m_previousCpuSamples.erase(previousPid);

            // Check whether the current snapshot already
            // contains an entry marked as Exited.
            bool alreadyReported = false;

            for (const ProcessInfo& process : processes)
            {
                if (process.processId == previousPid &&
                    process.status == ProcessStatus::Exited &&
                    (!reused || IsSameProcessInstance(previousProcess, process)))
                {
                    alreadyReported = true;

                    break;
                }
            }

            if (!alreadyReported)
            {
                // Retain the last known name and PID.
                ProcessInfo exitedProcess =
                    previousProcess;

                exitedProcess.status =
                    ProcessStatus::Exited;

                // Invalidate current performance readings.
                exitedProcess.cpuUsageAvailable = false;
                exitedProcess.memoryUsageAvailable = false;
                exitedProcess.memoryPercentAvailable = false;

                exitedProcess.cpuUsage = 0.0;
                exitedProcess.memoryUsageMiB = 0.0;
                exitedProcess.memoryUsagePercent = 0.0;
                exitedProcess.threadCount = 0;

                // Retain the exited row for one cycle.
                exitedProcesses.push_back(exitedProcess);
            }
        }
    }

    // Save the active processes for the next comparison.
    m_previousProcesses.swap(currentProcesses);

    // Append the temporarily retained exited processes.
    processes.insert(
        processes.end(),
        exitedProcesses.begin(),
        exitedProcesses.end()
    );
}

