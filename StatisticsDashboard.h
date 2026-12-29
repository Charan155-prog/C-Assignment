#pragma once
#include <afxdialogex.h>
#include "resource.h"
#include "PerformanceStatistics.h"
#include "MemoryMonitor.h"
#include "AsyncCsvLogger.h"

class CStatisticsDashboard : public CDialogEx
{
public:
    CStatisticsDashboard(CWnd* parent = nullptr) : CDialogEx(IDD_STATISTICS_DASHBOARD, parent) {}
    void UpdatePerformance(const StatisticsInfo& cpu, const StatisticsInfo& memory, ULONGLONG elapsedMs);
    bool LogCycle(double cpuUsage, const MemoryInfo& memoryInfo);
    bool IsCsvLoggingEnabled() const { return m_logger.IsEnabled(); }
    bool IsProcessCsvLoggingEnabled() const { return m_processLogger.IsEnabled(); }
    bool LogProcessSnapshot(const std::vector<ProcessInfo>& snapshot,
        const SYSTEMTIME& collectionTime);
    void UpdateLayout();
    bool IsReady() const { return m_ready; }
    void RefreshLoggingDisplay();
    void StopCsvLogging();
protected:
    BOOL OnInitDialog() override;
    void OnOK() override {}
    void OnCancel() override {}
private:
    CStatic m_title, m_duration, m_total, m_cpuTitle, m_cpuMin, m_cpuMax, m_cpuAvg, m_cpuSamples;
    CStatic m_memTitle, m_memMin, m_memMax, m_memAvg, m_memSamples, m_note;
    CButton m_loggingCheck, m_processCheck;
    CString m_systemReportedError, m_processReportedError;
    bool m_browsing = false;
    bool m_reportingError = false;
    AsyncCsvLogger<CProcessCsvLogger> m_processLogger;
    AsyncCsvLogger<CCsvLogger> m_logger;
    bool m_ready = false;
    bool BindTextControl(CStatic& control, UINT id);
    void SetText(CStatic& c, const CString& text);
    CString Duration(ULONGLONG ms) const;
    afx_msg void OnLoggingClicked();
    afx_msg void OnProcessLoggingClicked();
    bool SelectSaveFolder(CString& folder, LPCTSTR title);
    void ShowLoggingError(const CString& message);
    DECLARE_MESSAGE_MAP()
};
