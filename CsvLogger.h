#pragma once
#include <afx.h>
#include <string>
#include "MemoryMonitor.h"

// Common Windows file handling for both CSV loggers.
// Owned exclusively by the corresponding background logging thread.
class CsvFile
{
public:
    virtual ~CsvFile();
    CsvFile(const CsvFile&) = delete;
    CsvFile& operator=(const CsvFile&) = delete;

    bool Stop();
    void Abort() noexcept;
    bool IsEnabled() const { return m_file != INVALID_HANDLE_VALUE; }
    CString FilePath() const { return m_path; }
    CString LastError() const { return m_error; }
    unsigned long long RecordsSaved() const { return m_count; }

protected:
    CsvFile() = default;
    bool StartFile(const CString& folder, LPCTSTR prefix, const char* header);
    bool WriteRecords(const std::string& data, unsigned long long rows);
    bool Fail(LPCTSTR message);
    static std::string FormatTimestamp(const SYSTEMTIME& time);

private:
    bool WriteText(const char* text, DWORD length);
    void SetError(LPCTSTR message, DWORD code);

    HANDLE m_file = INVALID_HANDLE_VALUE;
    unsigned long long m_count = 0;
    CString m_folder;
    bool m_canResume = false;
    ULONGLONG m_expectedSize = 0;
    BY_HANDLE_FILE_INFORMATION m_fileIdentity = {};
    CString m_path;
    CString m_error;
};


// System performance CSV formatting; file operations are inherited.
class CCsvLogger : public CsvFile
{
public:
    bool Start(const CString& folder);
    bool WriteCycle(double cpuUsage, const MemoryInfo& memoryInfo, const SYSTEMTIME& time);
};
