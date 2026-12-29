#include "pch.h"
#include "ProcessCsvLogger.h"
#include <iomanip>
#include <locale>
#include <sstream>

bool CProcessCsvLogger::Start(const CString& folder)
{
    // UTF-8 BOM helps spreadsheet applications recognize Unicode process names.
    return StartFile(folder, _T("ProcessLogs"),
        "\xEF\xBB\xBF"
        "DateTime,ProcessName,ProcessID,CPU_Usage_Percent,"
        "Memory_Usage_MiB,Memory_Usage_Percent,ThreadCount\r\n");
}

// Convert a Windows Unicode process name to a quoted UTF-8 CSV field.
static bool AppendProcessName(std::ostringstream& output,
    const std::wstring& name)
{
    output << '"';
    if (!name.empty())
    {
        int length = ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
            name.data(), static_cast<int>(name.size()), nullptr, 0,
            nullptr, nullptr);
        if (length <= 0)
            return false;

        std::string utf8(length, '\0');
        if (::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
            name.data(), static_cast<int>(name.size()), &utf8[0],
            length, nullptr, nullptr) != length)
            return false;

        for (char c : utf8)
        {
            if (c == '"')
                output << '"'; // Escape quotes inside a CSV field.
            output << c;
        }
    }
    output << '"';
    return true;
}

static void AppendMetric(std::ostringstream& output, double value,
    bool available)
{
    if (available)
        output << value;
    else
        output << "N/A";
}

bool CProcessCsvLogger::WriteSnapshot(
    const std::vector<ProcessInfo>& processes,
    const SYSTEMTIME& collectionTime)
{
    if (!IsEnabled())
        return false;

    // All records in a snapshot share its collection completion time.
    const std::string time = FormatTimestamp(collectionTime);
    std::ostringstream batch;
    batch.exceptions(std::ios::badbit | std::ios::failbit);
    batch.imbue(std::locale::classic());
    batch << std::fixed << std::setprecision(2);
    unsigned long long rows = 0;

    // Prepare one batch from the full, unfiltered snapshot.
    for (const ProcessInfo& process : processes)
    {
        if (process.status == ProcessStatus::Exited)
            continue;

        batch << time << ',';
        if (!AppendProcessName(batch, process.processName))
        {
            return Fail(_T("Unable to encode a process name."));
        }
        batch << ',' << process.processId << ',';
        AppendMetric(batch, process.cpuUsage, process.cpuUsageAvailable);
        batch << ',';
        AppendMetric(batch, process.memoryUsageMiB, process.memoryUsageAvailable);
        batch << ',';
        AppendMetric(batch, process.memoryUsagePercent, process.memoryPercentAvailable);
        batch << ',' << process.threadCount << "\r\n";
        ++rows;
    }

    if (rows == 0)
        return true;

    // One write per snapshot; never reopen the file for each process.
    return WriteRecords(batch.str(), rows);
}
