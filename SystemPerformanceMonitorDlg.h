#pragma once

#include <afxdialogex.h>
#include <afxcmn.h>
#include "resource.h"
#include "CpuDashboard.h"
#include "MemoryDashboard.h"
#include "ProcessMonitor.h"
#include "ProcessDashboard.h"
#include "StatisticsDashboard.h"


// Main application dialog.
class CSystemPerformanceMonitorDlg : public CDialogEx
{
public:

    // Constructor.
    CSystemPerformanceMonitorDlg(
        CWnd* pParent = nullptr
    );

#ifdef AFX_DESIGN_TIME
    enum
    {
        IDD = IDD_SYSTEMPERFORMANCEMONITOR_DIALOG
    };
#endif

protected:

    // Dialog data exchange.
    virtual void DoDataExchange(
        CDataExchange* pDX
    );

    // Initializes the main application dialog.
    virtual BOOL OnInitDialog() override;

    // Application icon.
    HICON m_hIcon;

    // Handles system menu commands.
    afx_msg void OnSysCommand(
        UINT nID,
        LPARAM lParam
    );

    // Handles application painting.
    afx_msg void OnPaint();

    // Handles minimized window icon.
    afx_msg HCURSOR OnQueryDragIcon();

    // Handles the shared monitoring timer.
    afx_msg void OnTimer(UINT_PTR nIDEvent);

    // Handles application destruction.
    afx_msg void OnDestroy();
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg void OnGetMinMaxInfo(MINMAXINFO* info);

    // Handles refresh interval selection.
    afx_msg void OnCbnSelChangeRefreshInterval();

    // Handles statistics reset.
    afx_msg void OnResetStatistics();

    // Handles dashboard tab selection.
    afx_msg void OnTabSelectionChanged(
        NMHDR* pNMHDR,
        LRESULT* pResult
    );

    DECLARE_MESSAGE_MAP()

private:
    CProcessDashboard m_processDashboard;
    CStatisticsDashboard m_statisticsDashboard;
    ULONGLONG m_monitoringStartTime = 0;

    // Creates and positions the dashboard dialogs.
    bool CreateDashboards();
    void LayoutControls(int width, int height);

    // Displays only the currently selected dashboard.
    void ShowSelectedDashboard();

    // Main tab navigation control.
    CTabCtrl m_monitorTab;

    // Independent monitoring dashboards.
    CCpuDashboard m_cpuDashboard;
    CMemoryDashboard m_memoryDashboard;

    // Common refresh interval controls.
    CStatic m_refreshIntervalLabel;
    CComboBox m_refreshIntervalCombo;
    CStatic m_activeIntervalText;

    // Shared statistics reset button.
    CButton m_resetStatisticsButton;
};
