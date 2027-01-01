#pragma once
// Windows counterparts of the POSIX terminal and crash-diagnostic code in
// server/main.cpp. Include only when _WIN32 is defined, after "enet_library.hpp":
// ENet pulls in winsock2.h, which must precede windows.h.
#include <windows.h>

#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <share.h>
#include <sys/stat.h>

#include <csignal>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace windows_support {

// The program's exit code, or -1 when it could not be started.
inline int run_and_wait(const char* path, const char* name, const char* argument) {
    return static_cast<int>(_spawnl(_P_WAIT, path, name, argument, nullptr));
}

inline bool is_terminal(FILE* stream) { return _isatty(_fileno(stream)) != 0; }
inline HANDLE output_handle(FILE* stream) { return reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(stream))); }

// The dashboard and event colors are ANSI sequences and the log text is UTF-8.
// Returns false when stdout is a console that cannot show ANSI sequences.
inline bool prepare_console(FILE* stream) {
    if (!is_terminal(stream)) return true;
    SetConsoleOutputCP(CP_UTF8);
    // Each unbuffered write is a slow console call. Callers already flush.
    std::setvbuf(stream, nullptr, _IOFBF, 64 * 1024);
    const HANDLE output = output_handle(stream);
    DWORD mode = 0;
    return GetConsoleMode(output, &mode) &&
           SetConsoleMode(output, mode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

inline bool terminal_size(FILE* stream, int& rows, int& columns) {
    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (!GetConsoleScreenBufferInfo(output_handle(stream), &info)) return false;
    rows = info.srWindow.Bottom - info.srWindow.Top + 1;
    columns = info.srWindow.Right - info.srWindow.Left + 1;
    return rows > 0 && columns > 0;
}

// Crash diagnostics. As on POSIX these are best effort: only static strings and
// stack storage are used, and execution is never resumed.
using CheckpointName = const char* (*)();
inline CheckpointName crash_checkpoint_text = nullptr;
inline std::wstring crash_log_storage;
inline const wchar_t* crash_log_path = nullptr;

inline void crash_write(int fd, const char* text) {
    unsigned int length = 0;
    while (text[length] != '\0') ++length;
    (void)_write(fd, text, length);
}

inline void crash_write_hex(int fd, unsigned long long value) {
    char text[19];
    size_t at = sizeof(text);
    text[--at] = '\0';
    do {
        text[--at] = "0123456789abcdef"[value & 15];
        value >>= 4;
    } while (value != 0);
    text[--at] = 'x';
    text[--at] = '0';
    crash_write(fd, text + at);
}

inline void crash_write_address(int fd, const void* address) {
    // Module-relative offsets survive address randomization, so they can be
    // resolved later against the matching PDB.
    HMODULE module = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCSTR>(address), &module) && module) {
        char path[MAX_PATH];
        const DWORD length = GetModuleFileNameA(module, path, MAX_PATH);
        if (length > 0 && length < MAX_PATH) {
            const char* name = path;
            for (const char* p = path; *p; ++p)
                if (*p == '\\' || *p == '/') name = p + 1;
            crash_write(fd, name);
            crash_write(fd, "+");
            crash_write_hex(fd, static_cast<unsigned long long>(
                static_cast<const char*>(address) - reinterpret_cast<const char*>(module)));
            return;
        }
    }
    crash_write_hex(fd, reinterpret_cast<unsigned long long>(address));
}

inline void write_crash_report(const char* kind, unsigned long long code, const void* fault_address) {
    int fd = -1;
    if (_wsopen_s(&fd, crash_log_path, _O_WRONLY | _O_CREAT | _O_APPEND | _O_BINARY,
                 _SH_DENYNO, _S_IREAD | _S_IWRITE) != 0 || fd < 0)
        return;
    crash_write(fd, "\n=== HARPOON SERVER FATAL ERROR ===\n");
    crash_write(fd, kind);
    crash_write_hex(fd, code);
    if (fault_address) {
        crash_write(fd, "\nFault address: ");
        crash_write_address(fd, fault_address);
    }
    crash_write(fd, "\nLast server checkpoint: ");
    crash_write(fd, crash_checkpoint_text ? crash_checkpoint_text() : "unknown");
    crash_write(fd, "\nNative backtrace (best effort):\n");
    void* frames[62];
    const USHORT count = CaptureStackBackTrace(0, 62, frames, nullptr);
    for (USHORT i = 0; i < count; ++i) {
        crash_write_address(fd, frames[i]);
        crash_write(fd, "\n");
    }
    crash_write(fd, "=== END FATAL ERROR ===\n");
    (void)_close(fd);
}

inline LONG WINAPI crash_exception_filter(EXCEPTION_POINTERS* info) {
    write_crash_report("Exception: ", info->ExceptionRecord->ExceptionCode,
                       info->ExceptionRecord->ExceptionAddress);
    return EXCEPTION_EXECUTE_HANDLER; // End the process with the exception code.
}

inline void crash_abort_handler(int signal_number) {
    write_crash_report("Signal: ", static_cast<unsigned long long>(signal_number), nullptr);
    _exit(128 + signal_number);
}

inline void install_crash_handlers(CheckpointName checkpoint_text, const std::filesystem::path& path) {
    crash_log_storage = path.native();
    crash_log_path = crash_log_storage.c_str();
    crash_checkpoint_text = checkpoint_text;
    // Leave enough stack to write the report after a stack overflow.
    ULONG reserve = 32 * 1024;
    SetThreadStackGuarantee(&reserve);
    SetUnhandledExceptionFilter(crash_exception_filter);
    std::signal(SIGABRT, crash_abort_handler); // assert, abort and std::terminate
#ifdef _MSC_VER
    // A dialog box would leave an unattended server hanging.
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
}

} // namespace windows_support
