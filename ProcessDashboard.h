#pragma once

#include <afxwin.h>
#include <afxdialogex.h>
#include <afxcmn.h>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <functional>
#include "resource.h"
#include "ProcessMonitor.h"

// Owns the process worker and displays its latest snapshot on the UI thread.
class CProcessDashboard : public CDialogEx
{
public:
    CProcessDashboard(CWnd* pParent = nullptr);
    ~CProcessDashboard() override;
    void UpdatePerformance();
    bool IsReady() const { return m_controlsReady && !m_workerFailed; }
    void UpdateLayout();

    void RefreshVisibleList();
    void StopMonitoring();
    // Called on the UI thread once per successful worker result.
    using SnapshotHandler = std::function<void(
        const std::vector<ProcessInfo>&, const SYSTEMTIME&)>;
    void SetSnapshotHandler(const SnapshotHandler& handler)
    {
        m_snapshotHandler = handler;
    }
    ULONGLONG GetSnapshotCount() const { return m_refreshCount; }
    SYSTEMTIME GetSnapshotTime() const { return m_latestSnapshotTime; }
    const std::vector<ProcessInfo>& GetLatestProcesses() const { return m_processes; }

protected:
    BOOL OnInitDialog() override;
    BOOL PreTranslateMessage(MSG* message) override;
    afx_msg void OnVScroll(UINT code, UINT position, CScrollBar* bar);
    void OnOK() override;
    void OnCancel() override;
    afx_msg void OnDestroy();
    afx_msg void OnSearchChanged();
    afx_msg LRESULT OnSearchReady(WPARAM, LPARAM);
    afx_msg void OnProcessDoubleClick(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnColumnClick(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnGetDisplayInfo(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg LRESULT OnSnapshotReady(WPARAM, LPARAM);
    afx_msg void OnCloseSelectedDetails();
    afx_msg LRESULT OnShowSelectedDetails(WPARAM, LPARAM);
    DECLARE_MESSAGE_MAP()

private:
    // Refresh the visible inline details from the complete cached snapshot.
    void UpdateSelectedProcessDetails();
    void RenderSelectedProcessDetails();
    bool InitializeColumns();
    bool BindSearchControls();
    bool MatchesSearch(const ProcessInfo& process) const;
    void UpdateSearchCount();
    void WorkerLoop(HWND window);
    void UpdateProcessSummary();
    void SortProcessList();
    void UpdateSortIndicator();
    CString GetCellText(const ProcessInfo& process, int column) const;
    static int CompareNumericValues(double a, bool aAvailable,
        double b, bool bAvailable, bool ascending);
    static CString GetStatusText(ProcessStatus status);

    // UI-thread-only state. The worker never accesses MFC controls.
    std::vector<ProcessInfo> m_processes;
    SnapshotHandler m_snapshotHandler;
    SYSTEMTIME m_latestSnapshotTime = {};
    std::vector<ProcessInfo> m_displayProcesses;
    CStatic m_processSummaryText;
    CListCtrl m_processList;
    CScrollBar m_scroll;
    int m_firstRow = 0;
    int m_wheelDelta = 0;
    int m_selection = -1;
    void ResizeProcessList();
    void ShowRows(int first, int selection);
    int SelectedIndex() const;
    CStatic m_selectedDetails;
    CButton m_closeSelectedDetails;
    ProcessInfo m_selectedProcess;
    bool m_detailsVisible = false;
    bool m_detailsMetricsAvailable = true;
    CString m_detailsNote;
    ProcessInfo m_pendingDetailsProcess;

    // Search controls and normalized query belong only to the UI thread.
    CStatic m_searchLabel;
    CEdit m_searchEdit;
    CStatic m_searchCountText;
    CString m_searchQuery;
    bool m_searchRefreshPending = false;
    bool m_controlsReady = false;
    bool m_snapshotValid = false;
    bool m_refreshFailed = false;
    bool m_workerFailed = false;
    int m_sortColumn = -1;
    bool m_sortAscending = false;
    ULONGLONG m_refreshCount = 0;
    ULONGLONG m_collectionMs = 0;
    ULONGLONG m_displayMs = 0;
    ULONGLONG m_skippedTicks = 0;

    // The mutex protects the single request/result mailbox.
    std::thread m_worker;
    std::mutex m_workerMutex;
    std::condition_variable m_workerWake;
    std::atomic<bool> m_stopRequested{false};
    bool m_busy = false;
    bool m_requestPending = false;
    bool m_resultReady = false;
    bool m_resultSuccess = false;
    ULONGLONG m_resultDuration = 0;
    std::vector<ProcessInfo> m_workerResult;
    SYSTEMTIME m_workerResultTime = {};
};
