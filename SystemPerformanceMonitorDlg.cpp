
// SystemPerformanceMonitorDlg.cpp : implementation file
//
#include "pch.h"
#include "framework.h"
#include "SystemPerformanceMonitor.h"
#include "SystemPerformanceMonitorDlg.h"
#include <afxdialogex.h>
#include "ProcessMonitor.h"
#include "ProcessDashboard.h"
#include <algorithm>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

// Shared system performance monitoring timer.
constexpr UINT_PTR SYSTEM_MONITOR_TIMER_ID = 1;

// Default refresh interval in milliseconds.
constexpr UINT DEFAULT_REFRESH_INTERVAL_MS = 1000;

// Dashboard tab indices.
constexpr int CPU_TAB_INDEX = 0;
constexpr int MEMORY_TAB_INDEX = 1;
constexpr int PROCESS_TAB_INDEX = 2;
constexpr int STATISTICS_TAB_INDEX = 3;

// CAboutDlg dialog used for App About

class CAboutDlg : public CDialogEx
{
public:
	CAboutDlg();

// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_ABOUTBOX };
#endif

	protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support

// Implementation
protected:
	DECLARE_MESSAGE_MAP()
};

CAboutDlg::CAboutDlg() : CDialogEx(IDD_ABOUTBOX)
{
}

void CAboutDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(CAboutDlg, CDialogEx)
END_MESSAGE_MAP()


// CSystemPerformanceMonitorDlg dialog



CSystemPerformanceMonitorDlg::CSystemPerformanceMonitorDlg(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_SYSTEMPERFORMANCEMONITOR_DIALOG, pParent)
{
	m_hIcon = AfxGetApp()->LoadIcon(IDR_MAINFRAME);
}

void CSystemPerformanceMonitorDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(
    CSystemPerformanceMonitorDlg,
    CDialogEx
)
    ON_WM_SYSCOMMAND()
    ON_WM_PAINT()
    ON_WM_QUERYDRAGICON()
    ON_WM_TIMER()
    ON_WM_DESTROY()
    ON_WM_SIZE()
    ON_WM_GETMINMAXINFO()

    ON_CBN_SELCHANGE(
        IDC_REFRESH_INTERVAL_COMBO,
        &CSystemPerformanceMonitorDlg::
            OnCbnSelChangeRefreshInterval
    )

    ON_BN_CLICKED(
        IDC_RESET_STATISTICS_BUTTON,
        &CSystemPerformanceMonitorDlg::
            OnResetStatistics
    )

    ON_NOTIFY(
        TCN_SELCHANGE,
        IDC_MONITOR_TAB,
        &CSystemPerformanceMonitorDlg::
            OnTabSelectionChanged
    )

END_MESSAGE_MAP()


// CSystemPerformanceMonitorDlg message handlers

BOOL CSystemPerformanceMonitorDlg::OnInitDialog()
{
    CDialogEx::OnInitDialog();


    // Set the application window title.
    SetWindowText(
        _T("Windows System & Process Performance Monitor")
    );

    // Set the initial application window dimensions.
    SetWindowPos(
        nullptr,
        0,
        0,
        1000,
        700,
        SWP_NOMOVE | SWP_NOZORDER
    );

    CenterWindow();

    // Set the application icons.
    SetIcon(m_hIcon, TRUE);
    SetIcon(m_hIcon, FALSE);

    // Add the About option to the system menu.
    CMenu* pSysMenu = GetSystemMenu(FALSE);

    if (pSysMenu != nullptr)
    {
        CString strAboutMenu;

        if (strAboutMenu.LoadString(IDS_ABOUTBOX) &&
            !strAboutMenu.IsEmpty())
        {
            pSysMenu->AppendMenu(MF_SEPARATOR);

            pSysMenu->AppendMenu(
                MF_STRING,
                IDM_ABOUTBOX,
                strAboutMenu
            );
        }
    }

    // All main controls already exist in the resource template.
    if (!m_monitorTab.SubclassDlgItem(IDC_MONITOR_TAB, this) ||
        !m_refreshIntervalLabel.SubclassDlgItem(IDC_REFRESH_INTERVAL_LABEL, this) ||
        !m_refreshIntervalCombo.SubclassDlgItem(IDC_REFRESH_INTERVAL_COMBO, this) ||
        !m_activeIntervalText.SubclassDlgItem(IDC_ACTIVE_INTERVAL_TEXT, this) ||
        !m_resetStatisticsButton.SubclassDlgItem(IDC_RESET_STATISTICS_BUTTON, this))
    {
        AfxMessageBox(_T("Failed to bind the main dialog controls."));
        EndDialog(IDCANCEL);
        return FALSE;
    }

    // The tab hosts child dialogs. Include it in dialog keyboard navigation
    // so focus can move out of a dashboard and back to the shared controls.
    m_monitorTab.ModifyStyleEx(0, WS_EX_CONTROLPARENT);

    // Insert items into the resource-defined tab control.
    if (m_monitorTab.InsertItem(CPU_TAB_INDEX, _T("CPU")) == -1 ||
        m_monitorTab.InsertItem(MEMORY_TAB_INDEX, _T("Memory")) == -1 ||
        m_monitorTab.InsertItem(PROCESS_TAB_INDEX, _T("Processes")) == -1 ||
        m_monitorTab.InsertItem(STATISTICS_TAB_INDEX, _T("Statistics")) == -1)
    {
        AfxMessageBox(_T("Failed to initialize monitoring tabs."));
        EndDialog(IDCANCEL);
        return FALSE;
    }

    // Create all independent dashboard dialogs from resources.
    if (!CreateDashboards())
    {
        AfxMessageBox(_T("Failed to initialize monitoring dashboards."));
        EndDialog(IDCANCEL);
        return FALSE;
    }

    // Add refresh intervals and store the milliseconds with each item.
    const LPCTSTR labels[] = { _T("500 ms"), _T("1 second"), _T("2 seconds"), _T("5 seconds") };
    const UINT intervals[] = { 500, 1000, 2000, 5000 };
    for (int i = 0; i < 4; ++i)
    {
        const int index = m_refreshIntervalCombo.AddString(labels[i]);
        if (index < 0 || m_refreshIntervalCombo.SetItemData(index, intervals[i]) == CB_ERR)
        {
            AfxMessageBox(_T("Failed to initialize refresh intervals."));
            EndDialog(IDCANCEL);
            return FALSE;
        }
    }
    m_refreshIntervalCombo.SetCurSel(1);

    // Show the CPU dashboard by default.
    m_monitorTab.SetCurSel(CPU_TAB_INDEX);

    m_monitoringStartTime = GetTickCount64();
    ShowSelectedDashboard();
    m_memoryDashboard.UpdatePerformance();
    CRect client;
    GetClientRect(&client);
    LayoutControls(client.Width(), client.Height());

    // Start continuous CPU and memory monitoring.
    if (SetTimer(
        SYSTEM_MONITOR_TIMER_ID,
        DEFAULT_REFRESH_INTERVAL_MS,
        nullptr) == 0)
    {
        AfxMessageBox(
            _T("Failed to start the monitoring timer.")
        );

        EndDialog(IDCANCEL);
        return FALSE;
    }

    // Let the modal dialog finish initialization before Windows resizes it.
    PostMessage(WM_SYSCOMMAND, SC_MAXIMIZE, 0);
    return TRUE;
}


void CSystemPerformanceMonitorDlg::OnSysCommand(UINT nID, LPARAM lParam)
{
	if ((nID & 0xFFF0) == IDM_ABOUTBOX)
	{
		CAboutDlg dlgAbout;
		dlgAbout.DoModal();
	}
	else
	{
		CDialogEx::OnSysCommand(nID, lParam);
	}
}

// If you add a minimize button to your dialog, you will need the code below
//  to draw the icon.  For MFC applications using the document/view model,
//  this is automatically done for you by the framework.

void CSystemPerformanceMonitorDlg::OnPaint()
{
	if (IsIconic())
	{
		CPaintDC dc(this); // device context for painting

		SendMessage(WM_ICONERASEBKGND, reinterpret_cast<WPARAM>(dc.GetSafeHdc()), 0);

		// Center icon in client rectangle
		int cxIcon = GetSystemMetrics(SM_CXICON);
		int cyIcon = GetSystemMetrics(SM_CYICON);
		CRect rect;
		GetClientRect(&rect);
		int x = (rect.Width() - cxIcon + 1) / 2;
		int y = (rect.Height() - cyIcon + 1) / 2;

		// Draw the icon
		dc.DrawIcon(x, y, m_hIcon);
	}
	else
	{
		CDialogEx::OnPaint();
	}
}

// The system calls this function to obtain the cursor to display while the user drags
//  the minimized window.
HCURSOR CSystemPerformanceMonitorDlg::OnQueryDragIcon()
{
	return static_cast<HCURSOR>(m_hIcon);
}


// Handles continuous system performance monitoring.
void CSystemPerformanceMonitorDlg::OnTimer(
    UINT_PTR nIDEvent)
{
    if (nIDEvent == SYSTEM_MONITOR_TIMER_ID)
    {
        m_cpuDashboard.UpdatePerformance();
        m_memoryDashboard.UpdatePerformance();
        double cpuUsage = 0.0; MemoryInfo memoryInfo = {};
        if (m_statisticsDashboard.IsCsvLoggingEnabled() && m_cpuDashboard.GetLatestCpuUsage(cpuUsage) && m_memoryDashboard.GetLatestMemoryInfo(memoryInfo))
            m_statisticsDashboard.LogCycle(cpuUsage, memoryInfo);
        m_processDashboard.UpdatePerformance();
        auto cpuStats = m_cpuDashboard.GetSessionStatistics();
        auto memoryStats = m_memoryDashboard.GetSessionStatistics();
        ULONGLONG elapsed = GetTickCount64() - m_monitoringStartTime;
        m_statisticsDashboard.UpdatePerformance(cpuStats, memoryStats, elapsed);
    }

    CDialogEx::OnTimer(nIDEvent);
}

// Releases resources when the application closes.
void CSystemPerformanceMonitorDlg::OnDestroy()
{
    // Stop the shared monitoring timer.
    KillTimer(SYSTEM_MONITOR_TIMER_ID);
    // Disconnect the snapshot receiver before destroying either dashboard.
    m_processDashboard.SetSnapshotHandler({});
    // Stop and join the collector before draining accepted CSV work.
    m_processDashboard.StopMonitoring();
    m_statisticsDashboard.StopCsvLogging();
    if (m_processDashboard.GetSafeHwnd() != nullptr)
    {
        m_processDashboard.DestroyWindow();
    }

    // Destroy the CPU child dialog if created.
    if (m_cpuDashboard.GetSafeHwnd() != nullptr)
    {
        m_cpuDashboard.DestroyWindow();
    }

    // Destroy the memory child dialog if created.
    if (m_memoryDashboard.GetSafeHwnd() != nullptr)
    {
        m_memoryDashboard.DestroyWindow();
    }
    if (m_statisticsDashboard.GetSafeHwnd() != nullptr)
    {
        m_statisticsDashboard.DestroyWindow();
    }

    // Perform standard MFC window cleanup.
    CDialogEx::OnDestroy();
}

void CSystemPerformanceMonitorDlg::OnSize(UINT nType, int cx, int cy)
{
    CDialogEx::OnSize(nType, cx, cy);
    if (nType != SIZE_MINIMIZED)
        LayoutControls(cx, cy);
}

void CSystemPerformanceMonitorDlg::LayoutControls(int cx, int cy)
{
    if (!m_resetStatisticsButton.GetSafeHwnd() || cx < 100 || cy < 150)
        return;
    if (!::IsWindow(m_cpuDashboard.GetSafeHwnd()) ||
        !::IsWindow(m_memoryDashboard.GetSafeHwnd()) ||
        !::IsWindow(m_processDashboard.GetSafeHwnd()) ||
        !::IsWindow(m_statisticsDashboard.GetSafeHwnd())) return;
    m_monitorTab.MoveWindow(10, 8, cx - 20, cy - 63, FALSE);
    CRect r;
    m_monitorTab.GetClientRect(&r);
    m_monitorTab.AdjustRect(FALSE, &r);
    r.DeflateRect(5, 5);
    m_cpuDashboard.MoveWindow(&r, FALSE);
    m_memoryDashboard.MoveWindow(&r, FALSE);
    m_processDashboard.MoveWindow(&r, FALSE);
    m_statisticsDashboard.MoveWindow(&r, FALSE);
    m_cpuDashboard.UpdateLayout();
    m_memoryDashboard.UpdateLayout();
    m_processDashboard.UpdateLayout();
    m_statisticsDashboard.UpdateLayout();
    m_refreshIntervalLabel.MoveWindow(20, cy-42, 120, 25);
    m_refreshIntervalCombo.MoveWindow(145, cy-45, 135, 130);
    m_activeIntervalText.MoveWindow(295, cy-42, (std::max)(0, cx-520), 25);
    m_resetStatisticsButton.MoveWindow(cx-210, cy-45, 190, 30);
    RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}


// Keep enough client area for the details panel and shared controls.
void CSystemPerformanceMonitorDlg::OnGetMinMaxInfo(MINMAXINFO* info)
{
    CDialogEx::OnGetMinMaxInfo(info);
    info->ptMinTrackSize.x = (std::max)(info->ptMinTrackSize.x, 760L);
    info->ptMinTrackSize.y = (std::max)(info->ptMinTrackSize.y, 540L);
}

// Changes the shared monitoring refresh interval.
void CSystemPerformanceMonitorDlg::OnCbnSelChangeRefreshInterval()
{
    // Retrieve the selected dropdown item.
    int selectedIndex =
        m_refreshIntervalCombo.GetCurSel();

    if (selectedIndex == CB_ERR)
    {
        return;
    }

    // Retrieve the associated interval in milliseconds.
    DWORD_PTR intervalData =
        m_refreshIntervalCombo.GetItemData(
            selectedIndex
        );

    // Validate the selected interval.
    if (intervalData ==
        static_cast<DWORD_PTR>(CB_ERR) ||
        intervalData == 0)
    {
        AfxMessageBox(
            _T("Invalid refresh interval.")
        );

        return;
    }

    UINT refreshInterval =
        static_cast<UINT>(intervalData);

    // Replace the existing monitoring timer.
    if (SetTimer(
        SYSTEM_MONITOR_TIMER_ID,
        refreshInterval,
        nullptr) == 0)
    {
        AfxMessageBox(
            _T("Failed to update monitoring timer.")
        );

        return;
    }

    // Update the active interval display.
    CString intervalText;

    intervalText.Format(
        _T("Active interval: %u ms"),
        refreshInterval
    );

    m_activeIntervalText.SetWindowText(
        intervalText
    );

    TRACE(
        _T("System refresh interval: %u ms\n"),
        refreshInterval
    );
}


// Resets statistics of the currently selected dashboard.
void CSystemPerformanceMonitorDlg::OnResetStatistics()
{
    // Retrieve the selected dashboard index.
    int selectedTab = m_monitorTab.GetCurSel();

    if (selectedTab == CPU_TAB_INDEX)
    {
        m_resetStatisticsButton.ShowWindow(SW_SHOW);
        // Reset CPU statistics only.
        m_cpuDashboard.ResetStatistics();
    }
    else if (selectedTab == MEMORY_TAB_INDEX)
    {
        m_resetStatisticsButton.ShowWindow(SW_SHOW);
        // Reset memory statistics only.
        m_memoryDashboard.ResetStatistics();
    }
}


// Handles changes in the selected dashboard.
void CSystemPerformanceMonitorDlg::OnTabSelectionChanged(
    NMHDR* pNMHDR,
    LRESULT* pResult)
{
    UNREFERENCED_PARAMETER(pNMHDR);

    // Display the newly selected dashboard.
    ShowSelectedDashboard();

    // Indicate successful notification handling.
    *pResult = 0;
}


// Creates and positions all monitoring dashboards.
bool CSystemPerformanceMonitorDlg::CreateDashboards()
{
    // Create the CPU dashboard as a modeless child dialog.
    if (!m_cpuDashboard.Create(
        IDD_CPU_DASHBOARD,
        &m_monitorTab) || !m_cpuDashboard.IsReady())
    {
        return false;
    }

    // Create the Processes dashboard as a child dialog.
    if (!m_processDashboard.Create(IDD_PROCESS_DASHBOARD, &m_monitorTab) ||
        !m_processDashboard.IsReady())
    {
        return false;
    }

    if (!m_statisticsDashboard.Create(IDD_STATISTICS_DASHBOARD, &m_monitorTab) ||
        !m_statisticsDashboard.IsReady())
        return false;

    // The process worker publishes results on the UI thread.
    // Log only fresh successful snapshots while process logging is enabled.
    m_processDashboard.SetSnapshotHandler(
        [this](const std::vector<ProcessInfo>& snapshot,
            const SYSTEMTIME& collectionTime)
        {
            if (m_statisticsDashboard.IsProcessCsvLoggingEnabled())
                m_statisticsDashboard.LogProcessSnapshot(snapshot, collectionTime);
        });

    // Create the Memory dashboard as a child dialog.
    if (!m_memoryDashboard.Create(
        IDD_MEMORY_DASHBOARD,
        &m_monitorTab) || !m_memoryDashboard.IsReady())
    {
        return false;
    }

    // Retrieve the tab control's internal rectangle.
    CRect dashboardRect;

    m_monitorTab.GetClientRect(&dashboardRect);

    // Exclude the tab headers from the available area.
    m_monitorTab.AdjustRect(
        FALSE,
        &dashboardRect
    );

    // Provide a small margin around each dashboard.
    dashboardRect.DeflateRect(5, 5);

    // Position all dialogs in the same display area.
    m_cpuDashboard.MoveWindow(&dashboardRect);

    m_memoryDashboard.MoveWindow(&dashboardRect);
    m_processDashboard.MoveWindow(&dashboardRect);
    m_statisticsDashboard.MoveWindow(&dashboardRect);

    // Adjust the controls to fit their new dimensions.
    m_cpuDashboard.UpdateLayout();

    m_memoryDashboard.UpdateLayout();
    m_processDashboard.UpdateLayout();
    m_statisticsDashboard.UpdateLayout();

    // Initially hide all dashboards.
    m_cpuDashboard.ShowWindow(SW_HIDE);

    m_memoryDashboard.ShowWindow(SW_HIDE);
    m_processDashboard.ShowWindow(SW_HIDE);
    m_statisticsDashboard.ShowWindow(SW_HIDE);

    return true;
}


// Displays only the currently selected dashboard.
void CSystemPerformanceMonitorDlg::ShowSelectedDashboard()
{
    // Retrieve the active tab index.
    int selectedTab = m_monitorTab.GetCurSel();

    m_cpuDashboard.ShowWindow(selectedTab == CPU_TAB_INDEX ? SW_SHOW : SW_HIDE);
    m_memoryDashboard.ShowWindow(selectedTab == MEMORY_TAB_INDEX ? SW_SHOW : SW_HIDE);
    m_processDashboard.ShowWindow(selectedTab == PROCESS_TAB_INDEX ? SW_SHOW : SW_HIDE);
    m_statisticsDashboard.ShowWindow(selectedTab == STATISTICS_TAB_INDEX ? SW_SHOW : SW_HIDE);
    if (selectedTab == STATISTICS_TAB_INDEX)
    {
        // Display the current session immediately instead of waiting for the timer.
        m_statisticsDashboard.UpdatePerformance(m_cpuDashboard.GetSessionStatistics(),
            m_memoryDashboard.GetSessionStatistics(),
            GetTickCount64() - m_monitoringStartTime);
    }

    if (selectedTab == PROCESS_TAB_INDEX)
    {
        // Render the latest cached snapshot immediately on tab selection.
        m_processDashboard.RefreshVisibleList();
    }
    m_resetStatisticsButton.ShowWindow((selectedTab == PROCESS_TAB_INDEX || selectedTab == STATISTICS_TAB_INDEX) ? SW_HIDE : SW_SHOW);
    if (selectedTab == CPU_TAB_INDEX)
    {
        m_resetStatisticsButton.SetWindowText(_T("Reset CPU Statistics"));
    }
    else if (selectedTab == MEMORY_TAB_INDEX)
    {
        m_resetStatisticsButton.SetWindowText(_T("Reset Memory Statistics"));
    }
}
