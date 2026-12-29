#pragma once

#include <afxdialogex.h>
#include "resource.h"
#include "CpuMonitor.h"
#include "PerformanceGraph.h"


// Independent dashboard for CPU performance monitoring.
class CCpuDashboard : public CDialogEx
{
public:
    StatisticsInfo GetSessionStatistics() const;
    bool GetLatestCpuUsage(double& value) const { if (!m_hasLatest) return false; value = m_latestUsage; return true; }
    const CpuMonitor& GetMonitor() const { return m_cpuMonitor; }

    // Constructor.
    CCpuDashboard(CWnd* pParent = nullptr);

    // Updates CPU information and graph history.
    void UpdatePerformance();
    bool IsReady() const { return m_ready; }

    // Resets the CPU utilization statistics.
    void ResetStatistics();

    // Adjusts dashboard controls to fit the available area.
    void UpdateLayout();

protected:

    // Initializes the CPU dashboard.
    virtual BOOL OnInitDialog() override;

    // Prevent Enter and Escape from closing the child dialog.
    virtual void OnOK() override;
    virtual void OnCancel() override;

private:

    // CPU monitoring backend.
    CpuMonitor m_cpuMonitor;

    // CPU dashboard text controls.
    CStatic m_cpuUsageText;
    CStatic m_minimumUsageText;
    CStatic m_maximumUsageText;
    CStatic m_averageUsageText;

    // CPU history graph.
    PerformanceGraph m_cpuHistoryGraph;
    double m_latestUsage = 0.0;
    bool m_hasLatest = false;
    bool m_ready = false;
};
