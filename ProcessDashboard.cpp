#include "pch.h"
#include "ProcessDashboard.h"
#include <algorithm>
#include <cwchar>

namespace
{
    constexpr UINT WM_PROCESS_SNAPSHOT_READY = WM_APP + 21;
    constexpr UINT WM_PROCESS_SEARCH_READY = WM_APP + 22;
    constexpr UINT WM_PROCESS_SHOW_DETAILS = WM_APP + 23;
}

BEGIN_MESSAGE_MAP(CProcessDashboard, CDialogEx)
    ON_NOTIFY(NM_DBLCLK, IDC_PROCESS_LIST, &CProcessDashboard::OnProcessDoubleClick)
    ON_NOTIFY(LVN_COLUMNCLICK, IDC_PROCESS_LIST, &CProcessDashboard::OnColumnClick)
    ON_NOTIFY(LVN_GETDISPINFO, IDC_PROCESS_LIST, &CProcessDashboard::OnGetDisplayInfo)
    ON_MESSAGE(WM_PROCESS_SNAPSHOT_READY, &CProcessDashboard::OnSnapshotReady)
    ON_BN_CLICKED(IDC_PROCESS_DETAILS_CLOSE, &CProcessDashboard::OnCloseSelectedDetails)
    ON_MESSAGE(WM_PROCESS_SHOW_DETAILS, &CProcessDashboard::OnShowSelectedDetails)
    ON_MESSAGE(WM_PROCESS_SEARCH_READY, &CProcessDashboard::OnSearchReady)
    ON_EN_CHANGE(IDC_PROCESS_SEARCH_EDIT, &CProcessDashboard::OnSearchChanged)
    ON_WM_VSCROLL()
    ON_WM_DESTROY()
END_MESSAGE_MAP()

// Column indices used by the process list.
enum ProcessColumn
{
    COLUMN_PROCESS_NAME = 0,
    COLUMN_PROCESS_ID,
    COLUMN_CPU_USAGE,
    COLUMN_MEMORY_USAGE,
    COLUMN_MEMORY_PERCENT,
    COLUMN_THREAD_COUNT,
    COLUMN_PROCESS_STATUS
};


// Constructor: associate the dashboard with its resource.
CProcessDashboard::CProcessDashboard(CWnd* pParent)
    : CDialogEx(IDD_PROCESS_DASHBOARD, pParent)
{
}


CProcessDashboard::~CProcessDashboard()
{
    StopMonitoring();
}

BOOL CProcessDashboard::OnInitDialog()
{
    CDialogEx::OnInitDialog();

    if (!m_processSummaryText.SubclassDlgItem(IDC_PROCESS_SUMMARY, this))
    {
        AfxMessageBox(_T("Failed to bind the process summary."));
        return TRUE;
    }

    // Bind resource-defined search controls before monitoring.
    if (!BindSearchControls())
    {
        m_processSummaryText.SetWindowText(_T("Failed to bind search controls."));
        return TRUE;
    }

    // Owner-data mode: Windows asks for cell text only when it needs it.
    // Keep the native list-view window procedure. MFC handles its notifications
    // in this dialog and provides the CListCtrl wrapper for list operations.
    if (!m_processList.SubclassDlgItem(IDC_PROCESS_LIST, this) ||
        !m_scroll.SubclassDlgItem(IDC_PROCESS_SCROLL, this))
    {
        m_processSummaryText.SetWindowText(_T("Failed to bind process list."));
        return TRUE;
    }

    m_processList.SetExtendedStyle(m_processList.GetExtendedStyle() |
        LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);

    if (!InitializeColumns())
    {
        m_processSummaryText.SetWindowText(_T("Failed to initialize process columns."));
        return TRUE;
    }

    if (!m_selectedDetails.SubclassDlgItem(IDC_PROCESS_DETAILS_TEXT, this) ||
        !m_closeSelectedDetails.SubclassDlgItem(IDC_PROCESS_DETAILS_CLOSE, this))
    {
        m_processSummaryText.SetWindowText(_T("Failed to bind process details controls."));
        return TRUE;
    }
    m_selectedDetails.ShowWindow(SW_HIDE);
    m_closeSelectedDetails.ShowWindow(SW_HIDE);

    m_controlsReady = true;
    m_sortColumn = COLUMN_CPU_USAGE;
    m_sortAscending = false;
    UpdateSortIndicator();

    // One persistent worker; pass only the native window handle to it.
    try
    {
        m_worker = std::thread(&CProcessDashboard::WorkerLoop, this, GetSafeHwnd());
    }
    catch (...)
    {
        m_workerFailed = true;
        m_processSummaryText.SetWindowText(_T("Failed to start process monitoring worker."));
        return TRUE;
    }

    UpdatePerformance();
    return TRUE;
}

// Binds the existing search bar controls.
bool CProcessDashboard::BindSearchControls()
{
    if (!m_searchLabel.SubclassDlgItem(IDC_PROCESS_SEARCH_LABEL, this))
        return false;
    if (!m_searchEdit.SubclassDlgItem(IDC_PROCESS_SEARCH_EDIT, this))
        return false;

    // Limit input length and show a hint when the edit box is empty.
    m_searchEdit.SetLimitText(260);
    m_searchEdit.SetCueBanner(L"Process name or PID", TRUE);

    if (!m_searchCountText.SubclassDlgItem(IDC_PROCESS_SEARCH_COUNT, this))
        return false;

    return true;
}

// Called whenever the text in the search box changes.
void CProcessDashboard::OnSearchChanged()
{
    if (!m_controlsReady)
        return;

    CString query;
    m_searchEdit.GetWindowText(query);
    query.Trim();
    query.MakeLower();

    // Avoid rebuilding the view if the normalized query is unchanged.
    if (query == m_searchQuery)
        return;

    m_searchQuery = query;
    // Defer list changes until the edit notification has returned.
    // Multiple text changes can share one pending refresh message.
    if (!m_searchRefreshPending)
    {
        m_searchRefreshPending = true;
        if (!PostMessage(WM_PROCESS_SEARCH_READY, 0, 0))
            m_searchRefreshPending = false;
    }
}

// Runs on the UI thread after the edit/button notification returns.
LRESULT CProcessDashboard::OnSearchReady(WPARAM, LPARAM)
{
    m_searchRefreshPending = false;
    if (m_controlsReady && IsWindowVisible())
        RefreshVisibleList();
    return 0;
}

// Checks whether a cached process matches the normalized search text.
bool CProcessDashboard::MatchesSearch(const ProcessInfo& process) const
{
    if (m_searchQuery.IsEmpty())
        return true;

    CString name(process.processName.c_str());
    name.MakeLower();
    if (name.Find(m_searchQuery) != -1)
        return true;

    // Search the decimal PID as text to support partial PID matching.
    CString pid;
    pid.Format(_T("%u"), static_cast<unsigned int>(process.processId));
    return pid.Find(m_searchQuery) != -1;
}

// Count displayed rows separately from the full system snapshot.
void CProcessDashboard::UpdateSearchCount()
{
    CString text;
    text.Format(_T("Showing %zu of %zu records"),
        m_displayProcesses.size(), m_processes.size());
    m_searchCountText.SetWindowText(text);
}

// Creates the seven columns of the process table.
bool CProcessDashboard::InitializeColumns()
{
    if (m_processList.InsertColumn(
        COLUMN_PROCESS_NAME,
        _T("Process Name"),
        LVCFMT_LEFT,
        210) == -1)
    {
        return false;
    }

    if (m_processList.InsertColumn(
        COLUMN_PROCESS_ID,
        _T("PID"),
        LVCFMT_RIGHT,
        75) == -1)
    {
        return false;
    }

    if (m_processList.InsertColumn(
        COLUMN_CPU_USAGE,
        _T("CPU Usage (%)"),
        LVCFMT_RIGHT,
        125) == -1)
    {
        return false;
    }

    if (m_processList.InsertColumn(
        COLUMN_MEMORY_USAGE,
        _T("Memory Usage"),
        LVCFMT_RIGHT,
        125) == -1)
    {
        return false;
    }

    if (m_processList.InsertColumn(
        COLUMN_MEMORY_PERCENT,
        _T("Memory Usage (%)"),
        LVCFMT_RIGHT,
        140) == -1)
    {
        return false;
    }

    if (m_processList.InsertColumn(
        COLUMN_THREAD_COUNT,
        _T("Threads"),
        LVCFMT_RIGHT,
        75) == -1)
    {
        return false;
    }

    if (m_processList.InsertColumn(
        COLUMN_PROCESS_STATUS,
        _T("Status"),
        LVCFMT_LEFT,
        115) == -1)
    {
        return false;
    }

    return true;
}


// Called by the existing shared timer. Never waits for a process scan.
void CProcessDashboard::UpdatePerformance()
{
    if (!m_controlsReady || m_workerFailed || m_stopRequested.load())
        return;

    {
        std::lock_guard<std::mutex> lock(m_workerMutex);
        // Skip a timer tick if the previous request is still outstanding.
        if (m_busy)
        {
            ++m_skippedTicks;
            return;
        }
        m_busy = true;
        m_requestPending = true;
    }
    m_workerWake.notify_one();
}

// Only this worker owns the backend and its previous CPU samples.
void CProcessDashboard::WorkerLoop(HWND window)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    ProcessMonitor monitor;

    while (true)
    {
        {
            std::unique_lock<std::mutex> lock(m_workerMutex);
            m_workerWake.wait(lock, [this] {
                return m_stopRequested.load() || m_requestPending;
            });
            if (m_stopRequested.load())
                return;
            m_requestPending = false;
        }

        // Do not hold the mutex during potentially expensive Windows calls.
        std::vector<ProcessInfo> snapshot;
        const ULONGLONG start = GetTickCount64();
        bool success = false;
        try
        {
            success = monitor.GetProcesses(snapshot, &m_stopRequested);
        }
        catch (CException* e)
        {
            e->Delete();
            ::OutputDebugString(_T("Process collection: MFC exception.\n"));
            success = false;
        }
        catch (const std::exception& e)
        {
            ::OutputDebugStringA(e.what());
            ::OutputDebugStringA("\n");
            success = false;
        }
        catch (...)
        {
            ::OutputDebugString(_T("Process collection: unknown exception.\n"));
            success = false;
        }
        const ULONGLONG duration = GetTickCount64() - start;
        SYSTEMTIME collectionTime = {};
        GetLocalTime(&collectionTime);

        {
            std::lock_guard<std::mutex> lock(m_workerMutex);
            if (m_stopRequested.load())
                return;
            m_workerResult.swap(snapshot);
            m_resultSuccess = success;
            m_resultDuration = duration;
            m_workerResultTime = collectionTime;
            m_resultReady = true;
        }

        // Asynchronous notification; no MFC calls or UI pointers on worker.
        if (!::PostMessage(window, WM_PROCESS_SNAPSHOT_READY, 0, 0))
        {
            ::OutputDebugString(_T("Process snapshot notification failed.\n"));
            std::lock_guard<std::mutex> lock(m_workerMutex);
            m_resultReady = false;
            m_busy = false;
        }
    }
}

// Windows invokes this handler on the UI thread, not the worker thread.
LRESULT CProcessDashboard::OnSnapshotReady(WPARAM, LPARAM)
{
    if (m_stopRequested.load())
        return 0;

    std::vector<ProcessInfo> snapshot;
    bool success = false;
    SYSTEMTIME collectionTime = {};
    {
        std::lock_guard<std::mutex> lock(m_workerMutex);
        if (!m_resultReady)
            return 0;
        snapshot.swap(m_workerResult);
        success = m_resultSuccess;
        m_collectionMs = m_resultDuration;
        collectionTime = m_workerResultTime;
        m_resultReady = false;
        m_busy = false;
    }

    m_refreshFailed = !success;
    if (success)
    {
        m_processes.swap(snapshot);
        m_latestSnapshotTime = collectionTime;
        m_snapshotValid = true;
        ++m_refreshCount;

        // Deliver the complete snapshot once, outside the worker mutex.
        if (m_snapshotHandler)
            m_snapshotHandler(m_processes, m_latestSnapshotTime);
    }

    // The visible inline details section also receives the latest snapshot.
    UpdateSelectedProcessDetails();

    // Hidden dashboards still collect data but do not update the table.
    if (IsWindowVisible())
        RefreshVisibleList();
    return 0;
}

void CProcessDashboard::RefreshVisibleList()
{
    if (!m_controlsReady || m_workerFailed || m_stopRequested.load())
        return;
    const ULONGLONG start = GetTickCount64();
    if (m_snapshotValid)
        SortProcessList();
    m_displayMs = GetTickCount64() - start;
    UpdateProcessSummary();
}

void CProcessDashboard::UpdateProcessSummary()
{
    if (m_refreshFailed)
    {
        m_processSummaryText.SetWindowText(_T("Refresh failed - displaying previous readings."));
        return;
    }
    if (!m_snapshotValid)
        return;

    unsigned int running = 0, inaccessible = 0, exited = 0;
    for (const ProcessInfo& p : m_processes)
    {
        switch (p.status)
        {
        case ProcessStatus::Running: ++running; break;
        case ProcessStatus::Inaccessible: ++inaccessible; break;
        case ProcessStatus::Exited: ++exited; break;
        }
    }
    CString text;
    // Keep performance counters internally; display only process counts.
    text.Format(_T("Active Processes: %u | Running: %u | Inaccessible: %u | Exited: %u"),
        running + inaccessible, running, inaccessible, exited);
    m_processSummaryText.SetWindowText(text);
}

int CProcessDashboard::CompareNumericValues(double a, bool aAvailable,
    double b, bool bAvailable, bool ascending)
{
    // Missing metrics always follow valid metrics, regardless of direction.
    if (aAvailable != bAvailable)
        return aAvailable ? -1 : 1;
    if (!aAvailable)
        return 0;
    int result = a < b ? -1 : (a > b ? 1 : 0);
    return ascending ? result : -result;
}

void CProcessDashboard::SortProcessList()
{
    // Remember the selected process instance before changing row indices.
    int selected = SelectedIndex();
    bool hadSelection = selected >= 0 &&
        static_cast<size_t>(selected) < m_displayProcesses.size();
    ProcessInfo selectedProcess;
    if (hadSelection)
        selectedProcess = m_displayProcesses[selected];


    // Filter a separate display vector, keeping the full snapshot intact.
    std::vector<ProcessInfo> sorted;
    sorted.reserve(m_processes.size());
    for (const ProcessInfo& process : m_processes)
    {
        if (MatchesSearch(process))
            sorted.push_back(process);
    }

    // Sort only the matching records, using the existing numeric comparator.
    std::sort(sorted.begin(), sorted.end(), [this](const ProcessInfo& a, const ProcessInfo& b) {
        int result = 0;
        const bool aLive = a.status != ProcessStatus::Exited;
        const bool bLive = b.status != ProcessStatus::Exited;
        switch (m_sortColumn)
        {
        case COLUMN_CPU_USAGE:
            result = CompareNumericValues(a.cpuUsage, aLive && a.cpuUsageAvailable,
                b.cpuUsage, bLive && b.cpuUsageAvailable, m_sortAscending);
            break;
        case COLUMN_MEMORY_USAGE:
            result = CompareNumericValues(a.memoryUsageMiB, aLive && a.memoryUsageAvailable,
                b.memoryUsageMiB, bLive && b.memoryUsageAvailable, m_sortAscending);
            break;
        case COLUMN_MEMORY_PERCENT:
            result = CompareNumericValues(a.memoryUsagePercent, aLive && a.memoryPercentAvailable,
                b.memoryUsagePercent, bLive && b.memoryPercentAvailable, m_sortAscending);
            break;
        }
        return result != 0 ? result < 0 : a.processId < b.processId;
    });

    int nextSelection = -1;
    if (hadSelection)
    {
        const auto match = std::find_if(sorted.begin(), sorted.end(),
            [&selectedProcess](const ProcessInfo& process)
            {
                return IsSameProcessInstance(process, selectedProcess);
            });
        if (match != sorted.end())
            nextSelection = static_cast<int>(match - sorted.begin());
    }

    m_displayProcesses.swap(sorted);
    ShowRows(m_firstRow, nextSelection);
    UpdateSearchCount();
}

void CProcessDashboard::OnColumnClick(NMHDR* pNMHDR, LRESULT* pResult)
{
    *pResult = 0;
    const int column = reinterpret_cast<NMLISTVIEW*>(pNMHDR)->iSubItem;
    if (column != COLUMN_CPU_USAGE && column != COLUMN_MEMORY_USAGE && column != COLUMN_MEMORY_PERCENT)
        return;
    if (m_sortColumn == column)
        m_sortAscending = !m_sortAscending;
    else
    {
        m_sortColumn = column;
        m_sortAscending = false;
    }
    UpdateSortIndicator();
    SortProcessList();
}

// Header arrows change only when the user changes sorting settings.
void CProcessDashboard::UpdateSortIndicator()
{
    CHeaderCtrl* header = m_processList.GetHeaderCtrl();
    if (header == nullptr)
        return;
    for (int column = 0; column < header->GetItemCount(); ++column)
    {
        HDITEM item = {};
        item.mask = HDI_FORMAT;
        if (!header->GetItem(column, &item))
            continue;
        item.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
        if (column == m_sortColumn)
            item.fmt |= m_sortAscending ? HDF_SORTUP : HDF_SORTDOWN;
        header->SetItem(column, &item);
    }
}

// Virtual list requests text for a particular visible row and column.
void CProcessDashboard::OnGetDisplayInfo(NMHDR* pNMHDR, LRESULT* pResult)
{
    *pResult = 0;
    NMLVDISPINFO* info = reinterpret_cast<NMLVDISPINFO*>(pNMHDR);
    LVITEM& item = info->item;
    if (!(item.mask & LVIF_TEXT) || item.pszText == nullptr || item.cchTextMax <= 0)
        return;
    CString text;
    if (item.iItem >= 0 && static_cast<size_t>(m_firstRow + item.iItem) < m_displayProcesses.size())
        text = GetCellText(m_displayProcesses[m_firstRow + item.iItem], item.iSubItem);
    // Copy into Windows' buffer rather than return a pointer to temporary text.
    _tcsncpy_s(item.pszText, static_cast<size_t>(item.cchTextMax), text.GetString(), _TRUNCATE);
}

CString CProcessDashboard::GetCellText(const ProcessInfo& p, int column) const
{
    CString text = _T("N/A");
    const bool live = p.status != ProcessStatus::Exited;
    switch (column)
    {
    case COLUMN_PROCESS_NAME: text = p.processName.c_str(); break;
    case COLUMN_PROCESS_ID: text.Format(_T("%u"), static_cast<unsigned int>(p.processId)); break;
    case COLUMN_CPU_USAGE:
        if (live && p.cpuUsageAvailable) text.Format(_T("%.2f%%"), p.cpuUsage);
        break;
    case COLUMN_MEMORY_USAGE:
        if (live && p.memoryUsageAvailable) text.Format(_T("%.2f MiB"), p.memoryUsageMiB);
        break;
    case COLUMN_MEMORY_PERCENT:
        if (live && p.memoryPercentAvailable) text.Format(_T("%.2f%%"), p.memoryUsagePercent);
        break;
    case COLUMN_THREAD_COUNT:
        if (live) text.Format(_T("%u"), static_cast<unsigned int>(p.threadCount));
        break;
    case COLUMN_PROCESS_STATUS: text = GetStatusText(p.status); break;
    }
    return text;
}

CString CProcessDashboard::GetStatusText(ProcessStatus status)
{
    switch (status)
    {
    case ProcessStatus::Running: return _T("Running");
    case ProcessStatus::Inaccessible: return _T("Inaccessible");
    case ProcessStatus::Exited: return _T("Exited");
    }
    return _T("Unknown");
}

// Signal cancellation and join before the window or worker state is destroyed.
void CProcessDashboard::StopMonitoring()
{
    {
        std::lock_guard<std::mutex> lock(m_workerMutex);
        m_stopRequested.store(true);
    }
    m_workerWake.notify_one();
    if (m_worker.joinable())
        m_worker.join();
}

void CProcessDashboard::OnDestroy()
{
    StopMonitoring();
    // Resource controls are subclassed and detach automatically on destruction.
    m_controlsReady = false;
    CDialogEx::OnDestroy();
}

// Adjusts controls to fit the available dashboard area.
void CProcessDashboard::UpdateLayout()
{
    // Ensure that dashboard initialization has completed.
    if (!m_controlsReady)
    {
        return;
    }

    // Retrieve the available client area.
    CRect clientRect;

    GetClientRect(&clientRect);

    // Ensure sufficient space is available.
    if (clientRect.Width() < 360 ||
        clientRect.Height() < 150)
    {
        return;
    }

    // Position the process summary.
    m_processSummaryText.MoveWindow(
        15,
        10,
        clientRect.Width() - 30,
        25
    );

    // Keep the search bar above the virtual list.
    const int editWidth = clientRect.Width() >= 650 ? 310 : 150;
    const int countX = 80 + editWidth + 15;
    m_searchLabel.MoveWindow(15, 39, 60, 25);
    m_searchEdit.MoveWindow(80, 35, editWidth, 29);
    m_searchCountText.MoveWindow(countX, 39,
        clientRect.Width() - countX - 15, 25);

    ResizeProcessList();
    // Reserve the vertical scrollbar before the first snapshot arrives.
    const int available = clientRect.Width() - 30 - 2 * GetSystemMetrics(SM_CXEDGE)
        - GetSystemMetrics(SM_CXVSCROLL);
    const int widths[] = { 210, 75, 125, 125, 140, 75, 115 };
    if (available >= 865)
    {
        int used = 0;
        for (int i = 0; i < 7; ++i)
        {
            const int width = i == 6 ? available - used : MulDiv(widths[i], available, 865);
            if (m_processList.GetColumnWidth(i) != width)
                m_processList.SetColumnWidth(i, width);
            used += width;
        }
    }
    m_selectedDetails.MoveWindow(15, clientRect.Height() - 155,
        clientRect.Width() - 30, 100, FALSE);
    m_closeSelectedDetails.MoveWindow(clientRect.Width() - 105,
        clientRect.Height() - 45, 90, 30, FALSE);
    RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}


// Opening or closing details only changes the list height.
void CProcessDashboard::ResizeProcessList()
{
    CRect area;
    GetClientRect(&area);
    const int height = area.Height() - (m_detailsVisible ? 240 : 90);
    const int barWidth = GetSystemMetrics(SM_CXVSCROLL);
    const int width = area.Width() - 30 - barWidth;
    if (width <= 0 || height <= 0)
        return;
    const int selection = SelectedIndex();
    m_processList.MoveWindow(15, 75, width, height, FALSE);
    m_scroll.MoveWindow(15 + width, 75, barWidth, height);
    ShowRows(m_firstRow, selection);
}

int CProcessDashboard::SelectedIndex() const
{
    const int row = m_processList.GetNextItem(-1, LVNI_SELECTED);
    if (row >= 0)
        return m_firstRow + row;
    // Retain an off-screen selection until it returns to view.
    if (m_selection >= m_firstRow && m_selection < m_firstRow + m_processList.GetItemCount())
        return -1;
    return m_selection;
}

// Keep only visible rows in the native control. Automation clients enumerate
// its entire item range synchronously, even in owner-data mode.
void CProcessDashboard::ShowRows(int first, int selection)
{
    const int total = static_cast<int>(m_displayProcesses.size());
    const int page = (std::max)(1, m_processList.GetCountPerPage());
    m_firstRow = (std::max)(0, (std::min)(first, total - page));
    m_selection = selection;
    SCROLLINFO info = { sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL };
    info.nMax = (std::max)(0, total - 1);
    info.nPage = page;
    info.nPos = m_firstRow;
    m_scroll.SetScrollInfo(&info);

    const int count = (std::min)(page, total);
    const int old = m_processList.GetNextItem(-1, LVNI_SELECTED);
    const int next = selection >= m_firstRow && selection < m_firstRow + count
        ? selection - m_firstRow : -1;
    const UINT flags = LVIS_SELECTED | LVIS_FOCUSED;
    if (old >= 0 && old != next)
        m_processList.SetItemState(old, 0, flags);
    if (count != m_processList.GetItemCount())
        m_processList.SetItemCountEx(count, LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL);
    if (next >= 0 && next != old)
        m_processList.SetItemState(next, flags, flags);
    m_processList.Invalidate(FALSE);
}

void CProcessDashboard::OnVScroll(UINT code, UINT position, CScrollBar* bar)
{
    if (!m_controlsReady || bar != &m_scroll)
    {
        CDialogEx::OnVScroll(code, position, bar);
        return;
    }
    SCROLLINFO info = { sizeof(info), SIF_ALL };
    if (!bar->GetScrollInfo(&info))
        return;
    int first = m_firstRow;
    switch (code)
    {
    case SB_LINEUP: --first; break;
    case SB_LINEDOWN: ++first; break;
    case SB_PAGEUP: first -= static_cast<int>(info.nPage); break;
    case SB_PAGEDOWN: first += static_cast<int>(info.nPage); break;
    case SB_TOP: first = 0; break;
    case SB_BOTTOM: first = info.nMax; break;
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION: first = info.nTrackPos; break;
    default: return;
    }
    ShowRows(first, SelectedIndex());
}

BOOL CProcessDashboard::PreTranslateMessage(MSG* msg)
{
    if (!m_controlsReady)
        return CDialogEx::PreTranslateMessage(msg);
    const int page = (std::max)(1, m_processList.GetItemCount());
    if (msg->message == WM_MOUSEWHEEL && !(msg->wParam & (MK_CONTROL | MK_SHIFT)))
    {
        UINT lines = 3;
        SystemParametersInfo(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
        m_wheelDelta += GET_WHEEL_DELTA_WPARAM(msg->wParam);
        const int steps = m_wheelDelta / WHEEL_DELTA;
        m_wheelDelta %= WHEEL_DELTA;
        if (steps)
            ShowRows(m_firstRow - steps * static_cast<int>((std::min)(lines, UINT(page))), SelectedIndex());
        return TRUE;
    }
    if (msg->hwnd == m_processList.GetSafeHwnd() && msg->message == WM_KEYDOWN &&
        !m_displayProcesses.empty() && GetKeyState(VK_CONTROL) >= 0)
    {
        const int last = static_cast<int>(m_displayProcesses.size()) - 1;
        int index = SelectedIndex();
        switch (msg->wParam)
        {
        case VK_HOME: index = 0; break;
        case VK_END: index = last; break;
        case VK_NEXT: index += page; break;
        case VK_PRIOR: index -= page; break;
        case VK_UP: --index; break;
        case VK_DOWN: ++index; break;
        default: return CDialogEx::PreTranslateMessage(msg);
        }
        index = (std::max)(0, (std::min)(last, index));
        ShowRows((std::min)(index, (std::max)(m_firstRow, index - page + 1)), index);
        return TRUE;
    }
    return CDialogEx::PreTranslateMessage(msg);
}
// Prevent Enter from closing the dashboard.
void CProcessDashboard::OnOK()
{
}


// Prevent Escape from closing the dashboard.
void CProcessDashboard::OnCancel()
{
}


// Open details for the actual double-clicked row, not a stale row index.
void CProcessDashboard::OnProcessDoubleClick(NMHDR* pNMHDR, LRESULT* pResult)
{
    *pResult = 0;
    const NMITEMACTIVATE* event = reinterpret_cast<const NMITEMACTIVATE*>(pNMHDR);
    if (event->iItem < 0)
        return;
    const int row = m_firstRow + event->iItem;
    if (!m_controlsReady || row < 0 ||
        static_cast<size_t>(row) >= m_displayProcesses.size())
        return;

    m_pendingDetailsProcess = m_displayProcesses[row];
    if (!PostMessage(WM_PROCESS_SHOW_DETAILS, 0, 0))
        TRACE(_T("Unable to queue process details.\n"));
}

LRESULT CProcessDashboard::OnShowSelectedDetails(WPARAM, LPARAM)
{
    if (!m_controlsReady)
        return 0;

    m_selectedProcess = m_pendingDetailsProcess;
    m_detailsMetricsAvailable = true;
    m_detailsNote.Empty();
    const bool opening = !m_detailsVisible;
    m_detailsVisible = true;
    UpdateSelectedProcessDetails();
    if (!opening)
        return 0;
    ResizeProcessList();
    Invalidate(FALSE);
    m_selectedDetails.ShowWindow(SW_SHOWNA);
    m_closeSelectedDetails.ShowWindow(SW_SHOWNA);
    return 0;
}

void CProcessDashboard::RenderSelectedProcessDetails()
{
    CString created = _T("N/A");
    const auto creationTime = m_selectedProcess.creationTime;
    const FILETIME utc = {static_cast<DWORD>(creationTime),
        static_cast<DWORD>(creationTime >> 32)};
    FILETIME local = {};
    SYSTEMTIME time = {};
    if (creationTime != 0 && FileTimeToLocalFileTime(&utc, &local) &&
        FileTimeToSystemTime(&local, &time))
    {
        created.Format(_T("%02d/%02d/%04d %02d:%02d:%02d"),
            time.wDay, time.wMonth, time.wYear, time.wHour, time.wMinute, time.wSecond);
    }

    const bool showMetrics = m_detailsMetricsAvailable &&
        m_selectedProcess.status != ProcessStatus::Exited;
    const CString unavailable = _T("N/A");
    const CString cpu = showMetrics ? GetCellText(m_selectedProcess, COLUMN_CPU_USAGE) : unavailable;
    const CString memory = showMetrics ? GetCellText(m_selectedProcess, COLUMN_MEMORY_USAGE) : unavailable;
    const CString ram = showMetrics ? GetCellText(m_selectedProcess, COLUMN_MEMORY_PERCENT) : unavailable;
    const CString threads = showMetrics ? GetCellText(m_selectedProcess, COLUMN_THREAD_COUNT) : unavailable;
    CString details;
    details.Format(_T("Selected Process Details\r\nName: %ls | PID: %u | Status: %s\r\n")
        _T("CPU: %s | Memory: %s | RAM: %s | Threads: %s\r\nCreated: %s\r\n%s"),
        m_selectedProcess.processName.c_str(), m_selectedProcess.processId,
        GetStatusText(m_selectedProcess.status).GetString(),
        cpu.GetString(), memory.GetString(), ram.GetString(), threads.GetString(),
        created.GetString(), m_detailsNote.GetString());
    CString previous;
    m_selectedDetails.GetWindowText(previous);
    if (previous != details)
        m_selectedDetails.SetWindowText(details);
}

void CProcessDashboard::OnCloseSelectedDetails()
{
    if (GetFocus() == &m_closeSelectedDetails)
        m_processList.SetFocus();
    m_detailsVisible = false;
    m_selectedDetails.ShowWindow(SW_HIDE);
    m_closeSelectedDetails.ShowWindow(SW_HIDE);
    ResizeProcessList();
}

void CProcessDashboard::UpdateSelectedProcessDetails()
{
    if (!m_detailsVisible)
        return;

    if (m_selectedProcess.status == ProcessStatus::Exited)
    {
        m_detailsNote = _T("Process exited; live tracking ended.");
        m_detailsMetricsAvailable = false;
    }
    else if (m_selectedProcess.creationTime == 0)
    {
        // Never follow an unverified PID. Retain only the selected cached reading.
        m_detailsNote = _T("Identity unavailable; reopen details to refresh.");
    }
    else if (m_refreshFailed)
    {
        m_detailsNote = _T("Refresh failed; showing last available readings.");
    }
    else if (m_snapshotValid)
    {
        const auto match = std::find_if(m_processes.begin(), m_processes.end(),
            [this](const ProcessInfo& process)
            {
                return IsSameProcessInstance(process, m_selectedProcess);
            });
        if (match != m_processes.end())
        {
            m_selectedProcess = *match;
            m_detailsMetricsAvailable = match->status != ProcessStatus::Exited;
            m_detailsNote = m_detailsMetricsAvailable ? _T("Latest process snapshot.") :
                _T("Process exited; live tracking ended.");
        }
        else
        {
            const auto unknown = std::find_if(m_processes.begin(), m_processes.end(),
                [this](const ProcessInfo& process)
                {
                    return process.processId == m_selectedProcess.processId &&
                        process.creationTime == 0 && process.status != ProcessStatus::Exited;
                });
            m_detailsMetricsAvailable = false;
            if (unknown != m_processes.end())
            {
                // Keep the last verified identity; do not copy another process's metrics.
                m_selectedProcess.status = ProcessStatus::Inaccessible;
                m_detailsNote = _T("Identity temporarily unavailable; metrics hidden.");
            }
            else
            {
                m_selectedProcess.status = ProcessStatus::Exited;
                m_detailsNote = _T("Process exited or was replaced; live tracking ended.");
            }
        }
    }
    RenderSelectedProcessDetails();
}
