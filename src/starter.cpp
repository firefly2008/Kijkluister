// Klein startprogramma op de oude plek (Program Files\Kijkluister\Kijkluister.exe), sinds de verhuizing naar
// Program Files\Mirasono (4.38). De updater van oudere versies start na het bijwerken dit pad; ook een snelkoppeling
// die nog naar de oude plek wijst blijft zo werken. De nieuwe versie ruimt de oude map daarna op.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <windows.h>

#include <string>

namespace {
bool start(const std::wstring &dir, const std::wstring &arguments)
{
    const std::wstring exe = dir + L"\\Mirasono.exe";
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    std::wstring command = L"\"" + exe + L"\" " + arguments;
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) {
        return false;
    }
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR arguments, int)
{
    // Waar staat Mirasono? De installer schrijft dat in het register
    wchar_t dir[MAX_PATH] = {};
    DWORD size = sizeof(dir);
    if (RegGetValueW(HKEY_LOCAL_MACHINE,
                     L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{6B0D5C1E-8E0B-4D53-9A61-B16C5C3EE2A7}_is1",
                     L"InstallLocation", RRF_RT_REG_SZ, nullptr, dir, &size) == ERROR_SUCCESS) {
        std::wstring found(dir);
        while (!found.empty() && found.back() == L'\\') {
            found.pop_back();
        }
        if (!found.empty() && start(found, arguments)) {
            return 0;
        }
    }
    const DWORD length = GetEnvironmentVariableW(L"ProgramFiles", dir, MAX_PATH);
    return length > 0 && length < MAX_PATH && start(std::wstring(dir) + L"\\Mirasono", arguments) ? 0 : 1;
}
