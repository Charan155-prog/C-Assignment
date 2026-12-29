#pragma once
#include "CsvLogger.h"
#include "ProcessMonitor.h"

// Process snapshot formatting; file operations are inherited.
class CProcessCsvLogger : public CsvFile
{
public:
    bool Start(const CString& folder);
    CString Path() const { return FilePath(); }
    unsigned long long Count() const { return RecordsSaved(); }

    bool WriteSnapshot(const std::vector<ProcessInfo>& processes,
        const SYSTEMTIME& collectionTime);
};
