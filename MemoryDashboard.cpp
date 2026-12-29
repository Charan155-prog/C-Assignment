#include "pch.h"
#include "MemoryDashboard.h"


// Constructor: associate the memory dialog resource.
CMemoryDashboard::CMemoryDashboard(CWnd* pParent)
    : CDialogEx(IDD_MEMORY_DASHBOARD, pParent)
{
}


// Initializes the memory dashboard controls.
BOOL CMemoryDashboard::OnInitDialog()
{
    CDialogEx::OnInitDialog();

    m_ready = m_totalMemoryText.SubclassDlgItem(IDC_MEMORY_TOTAL, this) &&
        m_usedMemoryText.SubclassDlgItem(IDC_MEMORY_USED, this) &&
        m_availableMemoryText.SubclassDlgItem(IDC_MEMORY_AVAILABLE, this) &&
        m_memoryUsageText.SubclassDlgItem(IDC_MEMORY_UTILIZATION, this) &&
        m_minimumUsageText.SubclassDlgItem(IDC_MEMORY_MINIMUM, this) &&
        m_maximumUsageText.SubclassDlgItem(IDC_MEMORY_MAXIMUM, this) &&
        m_averageUsageText.SubclassDlgItem(IDC_MEMORY_AVERAGE, this) &&
        m_memoryHistoryGraph.SubclassDlgItem(IDC_MEMORY_HISTORY_GRAPH, this);
    if (!m_ready)
        return TRUE;

    // Configure a memory-specific title and green line.
    m_memoryHistoryGraph.SetGraphAppearance(
        _T("Memory Utilization History"),
        RGB(0, 150, 80)
    );

    return TRUE;
}


// Retrieves and displays the current memory readings.
void CMemoryDashboard::UpdatePerformance()
{
    if (!m_ready) return;

    // A failed collection must not expose the previous sample to CSV logging.
    m_hasLatest = false;

    // Structure for receiving memory information.
    MemoryInfo memoryInfo = {};

    // Continue only when memory retrieval succeeds.
    if (!m_memoryMonitor.GetMemoryUsage(memoryInfo))
    {
        TRACE(_T("Failed to retrieve memory information.\n"));
        m_totalMemoryText.SetWindowText(_T("Total Physical RAM: N/A"));
        m_usedMemoryText.SetWindowText(_T("Used Physical RAM: N/A"));
        m_availableMemoryText.SetWindowText(_T("Available Physical RAM: N/A"));
        m_memoryUsageText.SetWindowText(_T("Memory Utilization: N/A"));

        return;
    }
    m_latestInfo = memoryInfo;
    m_hasLatest = true;

    CString displayText;

    // Update total physical RAM.
    displayText.Format(
        _T("Total Physical RAM: %.2f GiB"),
        memoryInfo.totalMemoryGiB
    );

    m_totalMemoryText.SetWindowText(displayText);

    // Update currently used physical RAM.
    displayText.Format(
        _T("Used Physical RAM: %.2f GiB"),
        memoryInfo.usedMemoryGiB
    );

    m_usedMemoryText.SetWindowText(displayText);

    // Update available physical RAM.
    displayText.Format(
        _T("Available Physical RAM: %.2f GiB"),
        memoryInfo.availableMemoryGiB
    );

    m_availableMemoryText.SetWindowText(displayText);

    // Update current memory utilization.
    displayText.Format(
        _T("Memory Utilization: %.2f%%"),
        memoryInfo.utilization
    );

    m_memoryUsageText.SetWindowText(displayText);

    // Update minimum memory utilization.
    displayText.Format(
        _T("Minimum Memory Usage: %.2f%%"),
        m_memoryMonitor.GetMinimumUsage()
    );

    m_minimumUsageText.SetWindowText(displayText);

    // Update maximum memory utilization.
    displayText.Format(
        _T("Maximum Memory Usage: %.2f%%"),
        m_memoryMonitor.GetMaximumUsage()
    );

    m_maximumUsageText.SetWindowText(displayText);

    // Update average memory utilization.
    displayText.Format(
        _T("Average Memory Usage: %.2f%%"),
        m_memoryMonitor.GetAverageUsage()
    );

    m_averageUsageText.SetWindowText(displayText);

    // Add the current utilization to the history graph.
    m_memoryHistoryGraph.AddSample(
        memoryInfo.utilization
    );
}


// Resets memory statistics without clearing graph history.
void CMemoryDashboard::ResetStatistics()
{
    if (!m_ready) return;
    m_memoryMonitor.ResetStatistics();

    m_minimumUsageText.SetWindowText(
        _T("Minimum Memory Usage: Waiting...")
    );

    m_maximumUsageText.SetWindowText(
        _T("Maximum Memory Usage: Waiting...")
    );

    m_averageUsageText.SetWindowText(
        _T("Average Memory Usage: Waiting...")
    );

    TRACE(_T("Memory statistics reset successfully.\n"));
}


// Prevent Enter from closing the dashboard.
void CMemoryDashboard::OnOK()
{
}


// Prevent Escape from closing the dashboard.
void CMemoryDashboard::OnCancel()
{
}


// Adjusts controls to fit the memory dashboard.
void CMemoryDashboard::UpdateLayout()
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

    // Divide the memory text area into two columns.
    int columnWidth =
        (clientRect.Width() - 60) / 2;

    int rightColumnX =
        40 + columnWidth;

    // Position memory information in the left column.
    m_totalMemoryText.MoveWindow(
        20, 15, columnWidth, 30
    );

    m_usedMemoryText.MoveWindow(
        20, 50, columnWidth, 30
    );

    m_availableMemoryText.MoveWindow(
        20, 85, columnWidth, 30
    );

    m_memoryUsageText.MoveWindow(
        20, 120, columnWidth, 30
    );

    // Position utilization statistics in the right column.
    m_minimumUsageText.MoveWindow(
        rightColumnX, 15, columnWidth, 30
    );

    m_maximumUsageText.MoveWindow(
        rightColumnX, 50, columnWidth, 30
    );

    m_averageUsageText.MoveWindow(
        rightColumnX, 85, columnWidth, 30
    );

    // Resize the memory graph to fit the available area.
    m_memoryHistoryGraph.MoveWindow(
        20,
        170,
        clientRect.Width() - 40,
        clientRect.Height() - 190
    );
}

StatisticsInfo CMemoryDashboard::GetSessionStatistics() const
{
    return m_memoryMonitor.GetSessionStatistics();
}
