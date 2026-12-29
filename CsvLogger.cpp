#include "pch.h"
#include "CsvLogger.h"
#include "ScopedHandle.h"
#include <cstring>
#include <iomanip>
#include <locale>
#include <sstream>

CsvFile::~CsvFile()
{
    try { Stop(); }
    catch (CException* e) { e->Delete(); Abort(); }
    catch (...) { Abort(); }
}

// Include the Windows error code to help diagnose file failures.
void CsvFile::SetError(LPCTSTR message, DWORD code)
{
    m_error.Format(_T("%s (Windows error %lu)."), message, code);
}

bool CsvFile::StartFile(const CString& folder, LPCTSTR prefix, const char* header)
{
    if (IsEnabled())
    {
        return true;
    }

    m_error.Empty();

    if (folder.IsEmpty())
    {
        m_error = _T("Select a save folder first.");
        return false;
    }

    // Validate the folder before opening or creating a file.
    const DWORD attributes = ::GetFileAttributes(folder);
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        SetError(_T("Unable to access the save folder"), ::GetLastError());
        return false;
    }
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY))
    {
        m_error = _T("The selected path is not a folder.");
        return false;
    }

    CString directory = folder;
    if (directory.Right(1) != _T("\\"))
        directory += _T("\\");

    const DWORD headerLength = static_cast<DWORD>(std::strlen(header));


    // Reopen only our last cleanly closed file in the same folder.
    // No new header is written when resuming an existing file.
    if (m_canResume && directory == m_folder && !m_path.IsEmpty())
    {
        HANDLE file = ::CreateFile(m_path, GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE)
        {
            ScopedHandle owner(file);
            BY_HANDLE_FILE_INFORMATION info = {};
            if (!::GetFileInformationByHandle(file, &info))
            {
                SetError(_T("Unable to inspect the existing CSV file"), ::GetLastError());
                return false;
            }

            const ULONGLONG size =
                (static_cast<ULONGLONG>(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
            const bool sameFile =
                info.dwVolumeSerialNumber == m_fileIdentity.dwVolumeSerialNumber &&
                info.nFileIndexHigh == m_fileIdentity.nFileIndexHigh &&
                info.nFileIndexLow == m_fileIdentity.nFileIndexLow;

            // Verify the exact header (including any UTF-8 BOM), expected
            // length and final CRLF. Do not scan the entire growing log.
            std::string existingHeader(headerLength, '\0');
            DWORD read = 0;
            LARGE_INTEGER offset = {};
            offset.QuadPart = -2;
            char ending[2] = {};
            const bool valid = sameFile && size == m_expectedSize &&
                size >= headerLength &&
                ::ReadFile(file, &existingHeader[0], headerLength, &read, nullptr) &&
                read == headerLength &&
                std::memcmp(existingHeader.data(), header, headerLength) == 0 &&
                ::SetFilePointerEx(file, offset, nullptr, FILE_END) &&
                ::ReadFile(file, ending, sizeof(ending), &read, nullptr) &&
                read == sizeof(ending) && ending[0] == '\r' && ending[1] == '\n';

            if (!valid)
            {
                m_error = _T("Existing CSV changed or is incomplete. Append refused.");
                return false;
            }

            // Explicitly position at EOF before any new records are written.
            offset.QuadPart = 0;
            if (!::SetFilePointerEx(file, offset, nullptr, FILE_END))
            {
                SetError(_T("Unable to seek to the end of the CSV file"), ::GetLastError());
                return false;
            }
            m_file = owner.Release();
            m_canResume = false;
            return true;
        }

        const DWORD error = ::GetLastError();
        if (error != ERROR_FILE_NOT_FOUND)
        {
            SetError(_T("Unable to reopen the existing CSV file"), error);
            return false;
        }
        // A deleted file is replaced by a new timestamped file, not recreated
        // under its old name. The new file receives its own header and count.
    }

    // Generate a fresh name using the local date and time.
    SYSTEMTIME time = {};
    GetLocalTime(&time);

    CString name;
    name.Format(
        _T("%s_%04u-%02u-%02u_%02u-%02u-%02u-%03u"),
        prefix,
        static_cast<unsigned>(time.wYear),
        static_cast<unsigned>(time.wMonth),
        static_cast<unsigned>(time.wDay),
        static_cast<unsigned>(time.wHour),
        static_cast<unsigned>(time.wMinute),
        static_cast<unsigned>(time.wSecond),
        static_cast<unsigned>(time.wMilliseconds)
    );

    // CREATE_NEW guarantees that existing files are not overwritten.
    for (unsigned int index = 0; index < 1000; ++index)
    {
        CString suffix;
        if (index != 0)
        {
            suffix.Format(_T("_%u"), index);
        }

        CString path = directory + name + suffix + _T(".csv");

        // Even if the last file was deleted, use a different filename.
        if (path == m_path)
            continue;

        m_file = ::CreateFile(
            path,
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ,
            nullptr,
            CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL,
            nullptr
        );

        if (m_file != INVALID_HANDLE_VALUE)
        {
            m_path = path;
            m_folder = directory;
            m_canResume = false;
            m_expectedSize = 0;
            m_count = 0;
            break;
        }

        DWORD error = ::GetLastError();
        if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS)
        {
            SetError(_T("Unable to create CSV file"), error);
            return false;
        }
    }

    if (!IsEnabled())
    {
        m_error = _T("Unable to generate an unused CSV filename.");
        return false;
    }

    // Remember the file identity so a replacement file cannot be resumed.
    if (!::GetFileInformationByHandle(m_file, &m_fileIdentity))
    {
        SetError(_T("Unable to identify the new CSV file"), ::GetLastError());
        Stop();
        return false;
    }

    if (!WriteText(header, headerLength))
    {
        Stop();
        return false;
    }

    return true;
}

// Write to the open file using normal Windows file caching.
bool CsvFile::WriteText(const char* text, DWORD length)
{
    DWORD written = 0;
    if (!::WriteFile(m_file, text, length, &written, nullptr))
    {
        SetError(_T("Unable to write CSV data"), ::GetLastError());
        return false;
    }

    if (written != length)
    {
        m_error = _T("Incomplete CSV write. Check the output file.");
        return false;
    }

    m_expectedSize += written;

    return true;
}

bool CsvFile::Stop()
{
    if (!IsEnabled())
    {
        return true;
    }

    HANDLE file = m_file;
    m_file = INVALID_HANDLE_VALUE;

    // Flush once at the end, not on every monitoring cycle.
    BOOL flushed = ::FlushFileBuffers(file);
    DWORD flushError = flushed ? ERROR_SUCCESS : ::GetLastError();

    BOOL closed = ::CloseHandle(file);
    DWORD closeError = closed ? ERROR_SUCCESS : ::GetLastError();

    // Preserve the original write error, if one occurred.
    if (!flushed && m_error.IsEmpty())
    {
        SetError(_T("Unable to flush CSV file"), flushError);
    }
    if (!closed && m_error.IsEmpty())
    {
        SetError(_T("Unable to close CSV file"), closeError);
    }

    // A failed write/flush/close may leave an incomplete file. Never resume it.
    m_canResume = flushed && closed && m_error.IsEmpty();
    return flushed && closed;
}

void CsvFile::Abort() noexcept
{
    m_canResume = false;
    if (m_file != INVALID_HANDLE_VALUE)
    {
        ::CloseHandle(m_file);
        m_file = INVALID_HANDLE_VALUE;
    }
}

// Use one date/time format for both CSV types, independent of Windows locale.
std::string CsvFile::FormatTimestamp(const SYSTEMTIME& time)
{
    std::ostringstream text;
    text.exceptions(std::ios::badbit | std::ios::failbit);
    text.imbue(std::locale::classic());
    text << std::setfill('0')
         << std::setw(4) << time.wYear << '-'
         << std::setw(2) << time.wMonth << '-'
         << std::setw(2) << time.wDay << ' '
         << std::setw(2) << time.wHour << ':'
         << std::setw(2) << time.wMinute << ':'
         << std::setw(2) << time.wSecond << '.'
         << std::setw(3) << time.wMilliseconds;
    return text.str();
}

bool CsvFile::WriteRecords(const std::string& data, unsigned long long rows)
{
    if (data.size() > MAXDWORD)
    {
        m_error = _T("CSV batch is too large to write.");
        Stop();
        return false;
    }
    if (!WriteText(data.data(), static_cast<DWORD>(data.size())))
    {
        Stop();
        return false;
    }
    m_count += rows;
    return true;
}

bool CsvFile::Fail(LPCTSTR message)
{
    m_error = message;
    Stop();
    return false;
}

// System performance CSV formatting.
bool CCsvLogger::Start(const CString& folder)
{
    return StartFile(folder, _T("SystemLogs"),
        "DateTime,CPU %,Total GiB,Used GiB,Available GiB,RAM %\r\n");
}

bool CCsvLogger::WriteCycle(double cpuUsage, const MemoryInfo& memoryInfo, const SYSTEMTIME& time)
{
    if (!IsEnabled())
    {
        return false;
    }

    // The classic locale always uses a decimal point in numeric fields.
    std::ostringstream line;
    line.exceptions(std::ios::badbit | std::ios::failbit);
    line.imbue(std::locale::classic());
    line << FormatTimestamp(time) << ','
         << std::fixed << std::setprecision(2)
         << cpuUsage << ','
         << memoryInfo.totalMemoryGiB << ','
         << memoryInfo.usedMemoryGiB << ','
         << memoryInfo.availableMemoryGiB << ','
         << memoryInfo.utilization << "\r\n";

    return WriteRecords(line.str(), 1);
}
