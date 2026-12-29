#pragma once
#include "CsvLogger.h"
#include "ProcessCsvLogger.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <utility>

// Each logger has a single owner thread, a bounded FIFO and cached UI state.
// No mutex is held during disk operations. MFC controls stay on the UI thread.
struct CsvJob
{
    double cpu = 0;
    MemoryInfo memory = {};
    SYSTEMTIME time = {};
    std::vector<ProcessInfo> processes;
};
inline bool WriteCsvJob(CCsvLogger& logger, const CsvJob& job)
{ return logger.WriteCycle(job.cpu, job.memory, job.time); }
inline bool WriteCsvJob(CProcessCsvLogger& logger, const CsvJob& job)
{ return logger.WriteSnapshot(job.processes, job.time); }
inline CString CsvPath(const CCsvLogger& logger) { return logger.FilePath(); }
inline CString CsvPath(const CProcessCsvLogger& logger) { return logger.Path(); }
inline unsigned long long CsvCount(const CCsvLogger& logger) { return logger.RecordsSaved(); }
inline unsigned long long CsvCount(const CProcessCsvLogger& logger) { return logger.Count(); }

// Only the UI calls Start, Stop, Submit and Shutdown. Worker owns all file I/O.
template<class Logger>
class AsyncCsvLogger
{
public:
    ~AsyncCsvLogger() { Shutdown(); }
    bool Start(const CString& folder)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_phase != Idle || m_quit) return false;
        try
        {
            m_folder = folder;
            m_error.Empty();
            m_overflow = false;
            if (!m_thread.joinable())
                m_thread = std::thread(&AsyncCsvLogger::Run, this);
            m_phase = Starting;
            m_wake.notify_one();
            return true;
        }
        catch (CException* e) { e->Delete(); }
        catch (...) {}
        m_error = _T("Unable to start CSV writer.");
        return false;
    }
    void Stop()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_phase == Starting) m_stopAfterStart = true;
        if (m_phase == Active) m_phase = Stopping;
        m_wake.notify_one();
    }
    void Shutdown()
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_quit = true;
            if (m_phase == Starting) m_stopAfterStart = true;
            if (m_phase == Active) m_phase = Stopping;
        }
        m_wake.notify_one();
        if (m_thread.joinable()) m_thread.join();
    }
    struct State
    {
        bool enabled, busy, transitioning, checked;
        CString path, error;
        unsigned long long count;
    };
    State GetState() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return {m_phase == Active, m_phase != Idle,
            m_phase == Starting || m_phase == Stopping,
            m_phase == Active || m_phase == Starting, m_path, m_error, m_count};
    }
    bool IsEnabled() const { std::lock_guard<std::mutex> lock(m_mutex); return m_phase == Active; }
    bool IsBusy() const { std::lock_guard<std::mutex> lock(m_mutex); return m_phase != Idle; }
    bool IsTransitioning() const { std::lock_guard<std::mutex> lock(m_mutex); return m_phase == Starting || m_phase == Stopping; }
    CString LastError() const { std::lock_guard<std::mutex> lock(m_mutex); return m_error; }
    CString FilePath() const { std::lock_guard<std::mutex> lock(m_mutex); return m_path; }
    CString Path() const { return FilePath(); }
    unsigned long long RecordsSaved() const { std::lock_guard<std::mutex> lock(m_mutex); return m_count; }
    unsigned long long Count() const { return RecordsSaved(); }
    bool WriteCycle(double cpu, const MemoryInfo& memory)
    {
        CsvJob job; job.cpu = cpu; job.memory = memory; ::GetLocalTime(&job.time);
        return Submit(std::move(job));
    }
    bool WriteSnapshot(const std::vector<ProcessInfo>& processes, const SYSTEMTIME& time)
    {
        // Bound each queued snapshot as well as the number of pending jobs.
        if (processes.size() > 16384) { Reject(); return false; }
        try
        {
            CsvJob job; job.time = time; job.processes = processes;
            return Submit(std::move(job));
        }
        catch (CException* e) { e->Delete(); }
        catch (...) {}
        Reject(); return false;
    }
private:
    enum Phase { Idle, Starting, Active, Stopping };
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::thread m_thread;
    std::deque<CsvJob> m_jobs;
    Phase m_phase = Idle;
    bool m_quit = false, m_stopAfterStart = false, m_overflow = false;
    CString m_folder, m_path, m_error;
    unsigned long long m_count = 0;
    Logger m_logger; // accessed only by worker after construction

    void Reject()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_phase == Active) { m_overflow = true; m_phase = Stopping; m_wake.notify_one(); }
    }
    bool Submit(CsvJob&& job)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_phase != Active) return false;
        if (m_jobs.size() < 16)
        {
            try { m_jobs.push_back(std::move(job)); m_wake.notify_one(); return true; }
            catch (CException* e) { e->Delete(); }
            catch (...) {}
        }
        // Never silently drop data and continue logging. Drain accepted jobs,
        // close the file and report why recording stopped.
        m_overflow = true; m_phase = Stopping; m_wake.notify_one();
        return false;
    }
    void Run()
    {
        if (!::SetThreadPriority(::GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL))
            ::OutputDebugString(_T("CSV worker priority could not be lowered.\n"));
        for (;;)
        {
            try
            {
                CsvJob job;
                CString folder;
                enum Action { Open, Write, Close } action;
                {
                    std::unique_lock<std::mutex> lock(m_mutex);
                    m_wake.wait(lock, [this] { return m_quit || m_phase == Starting || m_phase == Stopping || !m_jobs.empty(); });
                    if (m_phase == Idle && m_quit) return;
                    if (m_phase == Starting) { folder = m_folder; action = Open; }
                    else if (!m_jobs.empty()) { job = std::move(m_jobs.front()); m_jobs.pop_front(); action = Write; }
                    else if (m_phase == Stopping) action = Close;
                    else continue;
                }
                bool ok = false;
                if (action == Open) ok = m_logger.Start(folder);
                else if (action == Write) ok = WriteCsvJob(m_logger, job);
                else ok = m_logger.Stop();
                if (!ok && m_logger.IsEnabled()) m_logger.Abort();
                // Cache state after I/O, never expose the backend to the UI.
                CString path = CsvPath(m_logger), error = m_logger.LastError();
                const auto count = CsvCount(m_logger);
                std::lock_guard<std::mutex> lock(m_mutex);
                m_path = path; m_count = count; m_error = error;
                if (!ok)
                {
                    m_jobs.clear(); m_phase = Idle; m_stopAfterStart = false;
                    if (m_error.IsEmpty()) m_error = _T("CSV operation failed.");
                    if (action == Write) m_error += _T(" Pending records discarded.");
                }
                else if (action == Open)
                {
                    m_phase = (m_stopAfterStart || m_quit) ? Stopping : Active;
                    m_stopAfterStart = false;
                }
                else if (action == Close)
                {
                    if (m_overflow) m_error = _T("CSV queue full or allocation failed. Recording stopped.");
                    m_phase = Idle;
                }
            }
            catch (CException* e) { e->Delete(); Recover(); }
            catch (...) { Recover(); }
        }
    }
    void Recover()
    {
        m_logger.Abort();
        std::lock_guard<std::mutex> lock(m_mutex);
        m_jobs.clear(); m_phase = Idle; m_stopAfterStart = false;
        m_count = CsvCount(m_logger);
        // Error reporting itself may fail under extreme memory pressure.
        try { m_path = CsvPath(m_logger); m_error = _T("CSV exception; recording stopped and pending records discarded."); }
        catch (CException* e) { e->Delete(); }
        catch (...) {}
    }
};
