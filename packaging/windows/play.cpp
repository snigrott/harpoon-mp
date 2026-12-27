// Play Harpoon MP.exe: asks for a side, starts the server without a window and the client,
// and ends the server when the client closes. "blue", "red" or "neutral" skips the question.
#include <windows.h>
#include <commctrl.h>
#include <string>

static HANDLE start(HANDLE job, const std::wstring& program, const std::wstring& arguments, HANDLE output) {
    STARTUPINFOW info{};
    info.cb = sizeof(info);
    if (output) {
        info.dwFlags = STARTF_USESTDHANDLES;
        info.hStdOutput = info.hStdError = output;
    }
    PROCESS_INFORMATION process{};
    std::wstring line = L"\"" + program + L"\" " + arguments;
    if (!CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, output != nullptr, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &info, &process)) return nullptr;
    AssignProcessToJobObject(job, process.hProcess); // Ends with this program, whatever happens to it.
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

    std::wstring side(arguments);
    if (side != L"blue" && side != L"red" && side != L"neutral") {
        const TASKDIALOG_BUTTON sides[]{{101, L"Blue\nThe computer commands Red"}, {102, L"Red\nThe computer commands Blue"},
                                        {103, L"Neutral\nWatch the computer command both"}};
        TASKDIALOGCONFIG ask{};
        ask.cbSize = sizeof(ask);
        ask.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION;
        ask.pszWindowTitle = L"Harpoon MP";
        ask.pszMainInstruction = L"Which side do you want to play?";
        ask.cButtons = 3;
        ask.pButtons = sides;
        int chosen = 0;
        if (FAILED(TaskDialogIndirect(&ask, &chosen, nullptr, nullptr))) return fail(L"The question for your side could not be shown.");
        if (chosen < 101 || chosen > 103) return 0;
        side = chosen == 101 ? L"blue" : chosen == 102 ? L"red" : L"neutral";
    }

    const HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));

    CreateDirectoryW(L"logs", nullptr);
    SetEnvironmentVariableW(L"HARPOON_CLIENT_LOG", (here + L"\\logs\\client.log").c_str());
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    const HANDLE log = CreateFileW(L"logs\\server-console.log", GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (log == INVALID_HANDLE_VALUE) return fail(L"Cannot write to the folder logs in\n" + here);
    // Only this computer can connect, so Windows does not ask about the firewall.
    const HANDLE server = start(job, here + L"\\sim_server.exe", L"--bind=127.0.0.1", log);
    if (!server || WaitForSingleObject(server, 3000) != WAIT_TIMEOUT)
        return fail(L"The server did not start. Is another copy of the game running?\n\nDetails are in logs\\server-console.log in\n" + here);
    const HANDLE client = start(job, here + L"\\sim_client.exe", side + L" 127.0.0.1", nullptr);
    if (!client) return fail(L"The game window could not be opened.");
    WaitForSingleObject(client, INFINITE);
    TerminateProcess(server, 0);
    WaitForSingleObject(server, 5000);
    return 0;
}
