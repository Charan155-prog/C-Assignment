#include "pch.h"
#include "CpuDashboard.h"


// Constructor: associate the dashboard with its dialog resource.
CCpuDashboard::CCpuDashboard(CWnd* pParent)
    : CDialogEx(IDD_CPU_DASHBOARD, pParent)
{
}


// Initializes the CPU dashboard controls.
BOOL CCpuDashboard::OnInitDialog()
{
    CDialogEx::OnInitDialog();
    m_ready = m_cpuUsageText.SubclassDlgItem(IDC_CPU_CURRENT_USAGE, this) &&
        m_minimumUsageText.SubclassDlgItem(IDC_CPU_MINIMUM_USAGE, this) &&
        m_maximumUsageText.SubclassDlgItem(IDC_CPU_MAXIMUM_USAGE, this) &&
        m_averageUsageText.SubclassDlgItem(IDC_CPU_AVERAGE_USAGE, this) &&
        m_cpuHistoryGraph.SubclassDlgItem(IDC_CPU_HISTORY_GRAPH, this);
    if (!m_ready)
        return TRUE;

    // Establish the initial CPU time baseline.
    double initialUsage = 0.0;
    m_cpuMonitor.GetCpuUsage(initialUsage);

    return TRUE;
}


// Retrieves and displays the latest CPU readings.
void CCpuDashboard::UpdatePerformance()
{
    if (!m_ready) return;

    // A failed collection must not expose the previous sample to CSV logging.
    m_hasLatest = false;

    double cpuUsage = 0.0;

    // Continue only when a valid CPU reading is available.
    if (!m_cpuMonitor.GetCpuUsage(cpuUsage))
    {
        m_cpuUsageText.SetWindowText(_T("Current CPU Usage: N/A"));
        return;
    }
    m_latestUsage = cpuUsage;
    m_hasLatest = true;

    CString displayText;

    // Update current CPU utilization.
    displayText.Format(
        _T("Current CPU Usage: %.2f%%"),
        cpuUsage
    );

    m_cpuUsageText.SetWindowText(displayText);

    // Update minimum CPU utilization.
    displayText.Format(
        _T("Minimum CPU Usage: %.2f%%"),
        m_cpuMonitor.GetMinimumUsage()
    );

    m_minimumUsageText.SetWindowText(displayText);

    // Update maximum CPU utilization.
    displayText.Format(
        _T("Maximum CPU Usage: %.2f%%"),
        m_cpuMonitor.GetMaximumUsage()
    );

    m_maximumUsageText.SetWindowText(displayText);

    // Update average CPU utilization.
    displayText.Format(
        _T("Average CPU Usage: %.2f%%"),
        m_cpuMonitor.GetAverageUsage()
    );

    m_averageUsageText.SetWindowText(displayText);

    // Add the current reading to the history graph.
    m_cpuHistoryGraph.AddSample(cpuUsage);
}


// Resets CPU statistics without clearing graph history.
void CCpuDashboard::ResetStatistics()
{
    if (!m_ready) return;
    m_cpuMonitor.ResetStatistics();

    m_minimumUsageText.SetWindowText(
        _T("Minimum CPU Usage: Waiting...")
    );

    m_maximumUsageText.SetWindowText(
        _T("Maximum CPU Usage: Waiting...")
    );

    m_averageUsageText.SetWindowText(
        _T("Average CPU Usage: Waiting...")
    );

    TRACE(_T("CPU statistics reset successfully.\n"));
}


// Prevent Enter from closing the dashboard.
void CCpuDashboard::OnOK()
{
}


// Prevent Escape from closing the dashboard.
void CCpuDashboard::OnCancel()
{
}


// Adjusts the graph to fit the CPU dashboard.
void CCpuDashboard::UpdateLayout()
{
    if (!m_ready) return;
    CRect clientRect;

    // Retrieve the available child dialog area.
    GetClientRect(&clientRect);

    // Ensure that enough space is available.
    if (clientRect.Width() < 100 ||
        clientRect.Height() < 250)
    {
        return;
    }

    // Resize the graph using the available space.
    m_cpuHistoryGraph.MoveWindow(
        20,
        170,
        clientRect.Width() - 40,
        clientRect.Height() - 190
    );
}

StatisticsInfo CCpuDashboard::GetSessionStatistics() const
{
    return m_cpuMonitor.GetSessionStatistics();
}
