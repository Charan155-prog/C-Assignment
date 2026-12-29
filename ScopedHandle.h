#pragma once
#include <Windows.h>

// Owns a Win32 handle and closes it even when a C++ exception occurs.
class ScopedHandle
{
public:
    explicit ScopedHandle(HANDLE handle) noexcept : m_handle(handle) {}
    ~ScopedHandle() { if (m_handle && m_handle != INVALID_HANDLE_VALUE) ::CloseHandle(m_handle); }
    ScopedHandle(const ScopedHandle&) = delete;
    ScopedHandle& operator=(const ScopedHandle&) = delete;
    HANDLE Release() noexcept
    {
        HANDLE handle = m_handle;
        m_handle = INVALID_HANDLE_VALUE;
        return handle;
    }
private:
    HANDLE m_handle;
};
