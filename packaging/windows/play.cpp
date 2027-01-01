// Play Harpoon MP.exe: opens the client's start window, which starts the server itself.
// With "blue", "red" or "neutral" it starts the default scenario at once: the server
// without a window and the client, and ends the server when the client closes.
#include <windows.h>
#include <string>

static HANDLE start(HANDLE job, const std::wstring& program, const std::wstring& arguments, HANDLE output, HANDLE input = nullptr) {
    STARTUPINFOW info{};
    info.cb = sizeof(info);
    if (output) {
        info.dwFlags = STARTF_USESTDHANDLES;
        info.hStdOutput = info.hStdError = output;
        info.hStdInput = input;
    }
    PROCESS_INFORMATION process{};
    std::wstring line = L"\"" + program + L"\" " + arguments;
    if (!CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, output != nullptr, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &info, &process)) return nullptr;
    if (job) AssignProcessToJobObject(job, process.hProcess); // Ends with this program, whatever happens to it.
    ResumeThread(process.hThread);
    CloseHandle(process.hThread);
    return process.hProcess;
}

static int fail(const std::wstring& text) {
    MessageBoxW(nullptr, text.c_str(), L"Harpoon MP", MB_ICONERROR);
    return 1;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR arguments, int) {
    wchar_t path[32768];
    GetModuleFileNameW(nullptr, path, 32768);
    std::wstring here(path);
    here.resize(here.find_last_of(L'\\'));
    SetCurrentDirectoryW(here.c_str()); // The game data is here.

    const std::wstring side(arguments);
    const bool choose = side != L"blue" && side != L"red" && side != L"neutral";

    const HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));

    CreateDirectoryW(L"logs", nullptr);
    SetEnvironmentVariableW(L"HARPOON_CLIENT_LOG", (here + L"\\logs\\client.log").c_str());
    if (choose) {
        const HANDLE window = start(nullptr, here + L"\\sim_client.exe", L"--start", nullptr);
        if (!window) return fail(L"The game window could not be opened.");
        WaitForSingleObject(window, INFINITE);
        CloseHandle(window);
        CloseHandle(job);
        return 0;
    }
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    const HANDLE log = CreateFileW(L"logs\\server-console.log", GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (log == INVALID_HANDLE_VALUE) return fail(L"Cannot write to the folder logs in\n" + here);
    // Only this computer can connect, so Windows does not ask about the firewall.
    HANDLE read = nullptr, write = nullptr;
    if (!CreatePipe(&read, &write, &inherit, 0)) return fail(L"Cannot create server shutdown pipe.");
    if (!SetHandleInformation(write, HANDLE_FLAG_INHERIT, 0)) return fail(L"Cannot protect server shutdown pipe.");
    const HANDLE server = start(nullptr, here + L"\\sim_server.exe", L"--bind=127.0.0.1 --stop-with-input --no-lobby --computer=on --no-debug-view", log, read);
    CloseHandle(read);
    CloseHandle(log);
    if (!server || WaitForSingleObject(server, 3000) != WAIT_TIMEOUT)
        return fail(L"The server did not start. Is another copy of the game running?\n\nDetails are in logs\\server-console.log in\n" + here);
    const HANDLE client = start(job, here + L"\\sim_client.exe", side + L" 127.0.0.1", nullptr);
    if (client) { WaitForSingleObject(client, INFINITE); CloseHandle(client); }
    CloseHandle(write); // EOF also works if the launcher crashes.
    const bool graceful = WaitForSingleObject(server, 30000) == WAIT_OBJECT_0;
    DWORD code = 1;
    if (graceful) GetExitCodeProcess(server, &code);
    else { TerminateProcess(server, 1); WaitForSingleObject(server, 5000); }
    CloseHandle(server);
    CloseHandle(job);
    if (!client) return fail(L"The game window could not be opened.");
    if (!graceful || code != 0) return fail(L"The server did not finish cleanly. See logs\\server-console.log.");
    return 0;
}
