#pragma once

#include <afxdialogex.h>
#include "resource.h"
#include "MemoryMonitor.h"
#include "PerformanceGraph.h"


// Independent dashboard for physical memory monitoring.
class CMemoryDashboard : public CDialogEx
{
public:
    StatisticsInfo GetSessionStatistics() const;
    bool GetLatestMemoryInfo(MemoryInfo& value) const { if (!m_hasLatest) return false; value = m_latestInfo; return true; }
    const MemoryMonitor& GetMonitor() const { return m_memoryMonitor; }

    // Constructor.
    CMemoryDashboard(CWnd* pParent = nullptr);

    // Updates memory readings and graph history.
    void UpdatePerformance();
    bool IsReady() const { return m_ready; }

    // Resets recorded memory statistics.
    void ResetStatistics();

    // Adjusts dashboard controls to fit the available area.
    void UpdateLayout();

protected:

    // Initializes the memory dashboard.
    virtual BOOL OnInitDialog() override;

    // Prevent accidental closing of the child dialog.
    virtual void OnOK() override;
    virtual void OnCancel() override;

private:

    // Physical memory monitoring backend.
    MemoryMonitor m_memoryMonitor;

    // Physical memory information controls.
    CStatic m_totalMemoryText;
    CStatic m_usedMemoryText;
    CStatic m_availableMemoryText;
    CStatic m_memoryUsageText;

    // Memory utilization statistics.
    CStatic m_minimumUsageText;
    CStatic m_maximumUsageText;
    CStatic m_averageUsageText;

    // Real-time memory utilization graph.
    PerformanceGraph m_memoryHistoryGraph;
    MemoryInfo m_latestInfo = {};
    bool m_hasLatest = false;
    bool m_ready = false;
};
