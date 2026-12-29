#include "pch.h"
#include "StatisticsDashboard.h"
#include <ShObjIdl.h>

#pragma comment(lib, "Ole32.lib")
#pragma comment(lib, "Uuid.lib")

BEGIN_MESSAGE_MAP(CStatisticsDashboard, CDialogEx)
    ON_BN_CLICKED(IDC_STATS_LOGGING_CHECK, &CStatisticsDashboard::OnLoggingClicked)
    ON_BN_CLICKED(IDC_STATS_PROCESS_CHECK, &CStatisticsDashboard::OnProcessLoggingClicked)
END_MESSAGE_MAP()

bool CStatisticsDashboard::BindTextControl(CStatic& control, UINT id)
{
    return control.SubclassDlgItem(id, this) != FALSE;
}

BOOL CStatisticsDashboard::OnInitDialog()
{
    CDialogEx::OnInitDialog();
    m_ready = BindTextControl(m_title, IDC_STATS_SESSION_TITLE) &&
        BindTextControl(m_duration, IDC_STATS_DURATION) &&
        BindTextControl(m_total, IDC_STATS_TOTAL_SAMPLES) &&
        BindTextControl(m_cpuTitle, IDC_STATS_CPU_TITLE) &&
        BindTextControl(m_cpuMin, IDC_STATS_CPU_MINIMUM) &&
        BindTextControl(m_cpuMax, IDC_STATS_CPU_MAXIMUM) &&
        BindTextControl(m_cpuAvg, IDC_STATS_CPU_AVERAGE) &&
        BindTextControl(m_cpuSamples, IDC_STATS_CPU_SAMPLES) &&
        BindTextControl(m_memTitle, IDC_STATS_MEMORY_TITLE) &&
        BindTextControl(m_memMin, IDC_STATS_MEMORY_MINIMUM) &&
        BindTextControl(m_memMax, IDC_STATS_MEMORY_MAXIMUM) &&
        BindTextControl(m_memAvg, IDC_STATS_MEMORY_AVERAGE) &&
        BindTextControl(m_memSamples, IDC_STATS_MEMORY_SAMPLES) &&
        BindTextControl(m_note, IDC_STATS_NOTE) &&
        m_loggingCheck.SubclassDlgItem(IDC_STATS_LOGGING_CHECK, this) &&
        m_processCheck.SubclassDlgItem(IDC_STATS_PROCESS_CHECK, this);

    if (m_ready)
    {
        m_loggingCheck.SetFont(GetFont());
        m_processCheck.SetFont(GetFont());
        m_loggingCheck.SetCheck(BST_UNCHECKED);
        m_processCheck.SetCheck(BST_UNCHECKED);
        UpdateLayout();
    }
    return TRUE;
}

// Errors are shown once on the UI thread, not as permanent dashboard text.
void CStatisticsDashboard::ShowLoggingError(const CString& message)
{
    m_reportingError = true;
    ::MessageBox(::GetAncestor(GetSafeHwnd(), GA_ROOT), message,
        _T("CSV Logging"), MB_OK | MB_ICONERROR);
    m_reportingError = false;
}

// Each checkbox opens its own folder picker. No path controls are required.
bool CStatisticsDashboard::SelectSaveFolder(CString& folder, LPCTSTR title)
{
    m_browsing = true;

    // Keep the existing native folder picker and balance COM initialization.
    HRESULT initialized = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    HRESULT result = initialized;
    if (SUCCEEDED(initialized))
    {
        IFileOpenDialog* dialog = nullptr;
        IShellItem* item = nullptr;
        PWSTR path = nullptr;

        try
        {
            result = ::CoCreateInstance(CLSID_FileOpenDialog, nullptr,
                CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
            if (SUCCEEDED(result))
            {
                FILEOPENDIALOGOPTIONS options = {};
                result = dialog->GetOptions(&options);
                if (SUCCEEDED(result))
                    result = dialog->SetOptions(static_cast<FILEOPENDIALOGOPTIONS>(
                        options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM |
                        FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR));
                if (SUCCEEDED(result))
                    result = dialog->SetTitle(title);
                if (SUCCEEDED(result))
                    result = dialog->Show(::GetAncestor(GetSafeHwnd(), GA_ROOT));
                if (SUCCEEDED(result))
                    result = dialog->GetResult(&item);
                if (SUCCEEDED(result))
                    result = item->GetDisplayName(SIGDN_FILESYSPATH, &path);
                if (SUCCEEDED(result))
                {
                    if (path && *path)
                        folder = path;
                    else
                        result = E_FAIL;
                }
            }
        }
        catch (CException* e)
        {
            e->Delete();
            result = E_FAIL;
        }
        catch (...)
        {
            result = E_FAIL;
        }

        ::CoTaskMemFree(path);
        if (item) item->Release();
        if (dialog) dialog->Release();
        ::CoUninitialize();
    }

    m_browsing = false;
    if (FAILED(result) && result != HRESULT_FROM_WIN32(ERROR_CANCELLED))
        ShowLoggingError(_T("Unable to select the save folder."));

    return SUCCEEDED(result) && !folder.IsEmpty();
}

// Start or stop system logging without affecting process logging.
void CStatisticsDashboard::OnLoggingClicked()
{
    if (!m_ready || m_browsing || m_reportingError)
        return;

    if (m_loggingCheck.GetCheck() == BST_CHECKED)
    {
        CString folder;
        if (SelectSaveFolder(folder, _T("Select folder for system CSV logs")))
        {
            m_systemReportedError.Empty();
            m_logger.Start(folder);
        }
    }
    else
        m_logger.Stop();

    // On cancellation the logger is still idle, so this unchecks the control.
    RefreshLoggingDisplay();
}

bool CStatisticsDashboard::LogCycle(double cpuUsage, const MemoryInfo& memoryInfo)
{
    // Recording is independent of the selected tab.
    return m_logger.WriteCycle(cpuUsage, memoryInfo);
}

void CStatisticsDashboard::OnProcessLoggingClicked()
{
    if (!m_ready || m_browsing || m_reportingError)
        return;

    if (m_processCheck.GetCheck() == BST_CHECKED)
    {
        CString folder;
        if (SelectSaveFolder(folder, _T("Select folder for process CSV logs")))
        {
            m_processReportedError.Empty();
            m_processLogger.Start(folder);
        }
    }
    else
        m_processLogger.Stop();

    RefreshLoggingDisplay();
}

bool CStatisticsDashboard::LogProcessSnapshot(
    const std::vector<ProcessInfo>& snapshot,
    const SYSTEMTIME& collectionTime)
{
    // Called once for each successful collection, even when hidden.
    return m_processLogger.WriteSnapshot(snapshot, collectionTime);
}

void CStatisticsDashboard::StopCsvLogging()
{
    // Drain accepted work and join before dashboard destruction.
    m_processLogger.Stop();
    m_logger.Stop();
    m_processLogger.Shutdown();
    m_logger.Shutdown();
    TRACE(_T("Process CSV shutdown: %s\n"), m_processLogger.LastError().GetString());
    TRACE(_T("System CSV shutdown: %s\n"), m_logger.LastError().GetString());
}

// Reflect the worker state without displaying paths, counts or status text.
void CStatisticsDashboard::RefreshLoggingDisplay()
{
    // Modal dialogs pump messages. Avoid recursive updates during a picker
    // or error dialog, and let monitoring continue on the normal timer.
    if (!m_ready || !IsWindowVisible() || m_browsing || m_reportingError)
        return;

    const auto systemState = m_logger.GetState();
    const auto processState = m_processLogger.GetState();

    const int systemCheck = systemState.checked ? BST_CHECKED : BST_UNCHECKED;
    const int processCheck = processState.checked ? BST_CHECKED : BST_UNCHECKED;
    if (m_loggingCheck.GetCheck() != systemCheck)
        m_loggingCheck.SetCheck(systemCheck);
    if (m_processCheck.GetCheck() != processCheck)
        m_processCheck.SetCheck(processCheck);

    // Disable only the logger that is opening or closing a file.
    const BOOL canSystemToggle = !systemState.transitioning;
    const BOOL canProcessToggle = !processState.transitioning;
    if (m_loggingCheck.IsWindowEnabled() != canSystemToggle)
        m_loggingCheck.EnableWindow(canSystemToggle);
    if (m_processCheck.IsWindowEnabled() != canProcessToggle)
        m_processCheck.EnableWindow(canProcessToggle);

    // Report each new error once. Errors while the tab is hidden are
    // reported when the Statistics tab is next displayed.
    CString errors;
    if (systemState.error != m_systemReportedError)
    {
        m_systemReportedError = systemState.error;
        if (!systemState.error.IsEmpty())
            errors = _T("System CSV: ") + systemState.error;
    }
    if (processState.error != m_processReportedError)
    {
        m_processReportedError = processState.error;
        if (!processState.error.IsEmpty())
        {
            if (!errors.IsEmpty()) errors += _T("\n\n");
            errors += _T("Process CSV: ") + processState.error;
        }
    }
    if (!errors.IsEmpty())
        ShowLoggingError(errors);
}

CString CStatisticsDashboard::Duration(ULONGLONG ms) const
{
    ULONGLONG s = ms / 1000;
    CString out;
    out.Format(_T("%02llu:%02llu:%02llu"), s / 3600, (s % 3600) / 60, s % 60);
    return out;
}

void CStatisticsDashboard::SetText(CStatic& c, const CString& text)
{
    CString old;
    c.GetWindowText(old);
    if (old != text)
        c.SetWindowText(text);
}

void CStatisticsDashboard::UpdatePerformance(const StatisticsInfo& cpu, const StatisticsInfo& memory, ULONGLONG elapsedMs)
{
    if (!m_ready || !IsWindowVisible()) return;
    CString text;
    text.Format(_T("Total Monitoring Duration: %s"), Duration(elapsedMs).GetString());
    SetText(m_duration, text);

    text.Format(_T("Total CPU + RAM Samples: %llu"), cpu.sampleCount + memory.sampleCount);
    SetText(m_total, text);

    // Both groups show lifetime statistics, even after a dashboard reset.
    const auto updateGroup = [this](const StatisticsInfo& stats,
        LPCTSTR name, CStatic& minimum, CStatic& maximum,
        CStatic& average, CStatic& samples)
    {
        CString value;
        if (stats.sampleCount > 0)
        {
            value.Format(_T("Minimum %s Usage: %.2f%%"), name, stats.minimumUsage);
            SetText(minimum, value);
            value.Format(_T("Maximum %s Usage: %.2f%%"), name, stats.maximumUsage);
            SetText(maximum, value);
            value.Format(_T("Average %s Usage: %.2f%%"), name, stats.averageUsage);
            SetText(average, value);
        }
        else
        {
            value.Format(_T("Minimum %s Usage: N/A"), name);
            SetText(minimum, value);
            value.Format(_T("Maximum %s Usage: N/A"), name);
            SetText(maximum, value);
            value.Format(_T("Average %s Usage: N/A"), name);
            SetText(average, value);
        }
        value.Format(_T("%s Samples Collected: %llu"), name, stats.sampleCount);
        SetText(samples, value);
    };

    updateGroup(cpu, _T("CPU"), m_cpuMin, m_cpuMax, m_cpuAvg, m_cpuSamples);
    updateGroup(memory, _T("Memory"), m_memMin, m_memMax, m_memAvg, m_memSamples);
    RefreshLoggingDisplay();
}

void CStatisticsDashboard::UpdateLayout()
{
    if (!m_ready || !GetSafeHwnd()) return;
    CRect r;
    GetClientRect(&r);
    int w = r.Width(), y = 12;
    if (w < 450) return;
    auto place = [&](CStatic& c, int x, int yy, int ww) { c.MoveWindow(x, yy, ww, 22); };
    place(m_title, 20, y, w - 40); y += 28; place(m_duration, 20, y, w/2-25); place(m_total, w/2+5, y, w/2-25); y += 38;
    place(m_cpuTitle, 20, y, w/2-25); place(m_memTitle, w/2+5, y, w/2-25); y += 28;
    place(m_cpuMin, 20, y, w/2-25); place(m_memMin, w/2+5, y, w/2-25); y += 24;
    place(m_cpuMax, 20, y, w/2-25); place(m_memMax, w/2+5, y, w/2-25); y += 24;
    place(m_cpuAvg, 20, y, w/2-25); place(m_memAvg, w/2+5, y, w/2-25); y += 24;
    place(m_cpuSamples, 20, y, w/2-25); place(m_memSamples, w/2+5, y, w/2-25); y += 28; place(m_note, 20, y, w-40); y += 28;
    // Only two checkboxes are needed; the folder picker opens on enable.
    y += 8;
    m_loggingCheck.MoveWindow(20, y, w - 40, 24);
    y += 30;
    m_processCheck.MoveWindow(20, y, w - 40, 24);
}
