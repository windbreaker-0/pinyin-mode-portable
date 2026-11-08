#include <windows.h>
#include <filesystem>
#include <cstdio>
#include <cstdlib>

namespace {
HANDLE process_handle(DWORD pid) {
    return pid ? OpenProcess(SYNCHRONIZE, FALSE, pid) : nullptr;
}
DWORD read_watchdog_pid(const std::filesystem::path& root) {
    FILE* file{};
    if (_wfopen_s(&file, (root / L"logs" / L"watchdog.pid").c_str(), L"rb") != 0) return 0;
    char bytes[64]{};
    std::fread(bytes, 1, sizeof(bytes)-1, file); std::fclose(file);
    char* p=bytes;
    while (*p && (*p < '0' || *p > '9')) ++p;
    return static_cast<DWORD>(std::strtoul(p, nullptr, 10));
}
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    wchar_t path[32768]{};
    GetModuleFileNameW(nullptr, path, 32768);
    const auto root = std::filesystem::path(path).parent_path();
    if (!std::filesystem::exists(root / L"bin" / L"PinyinModePortable.exe")) {
        MessageBoxW(nullptr, L"请将此关闭工具放在输入法同步程序的根目录中运行（该目录应有 bin 文件夹）。",
            L"未找到输入法同步程序", MB_OK | MB_ICONERROR); return 1;
    }
    HANDLE flag = CreateFileW((root / L"paused.flag").c_str(), GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (flag == INVALID_HANDLE_VALUE) {
        MessageBoxW(nullptr, L"无法写入停止标记，请确认此工具位于输入法同步程序的根目录，且目录可写。",
            L"关闭输入法同步失败", MB_OK | MB_ICONERROR); return 1;
    }
    CloseHandle(flag);
    HANDLE watchdog = process_handle(read_watchdog_pid(root));
    HWND app = FindWindowW(L"PinyinModePortable.LocalTest.01", nullptr);
    DWORD pid{};
    if (app) GetWindowThreadProcessId(app, &pid);
    HANDLE mainProcess = process_handle(pid);
    if (app) PostMessageW(app, WM_CLOSE, 0, 0);
    bool stopped = !mainProcess || WaitForSingleObject(mainProcess, 5000) == WAIT_OBJECT_0;
    bool guardStopped = !watchdog || WaitForSingleObject(watchdog, 5000) == WAIT_OBJECT_0;
    if (mainProcess) CloseHandle(mainProcess);
    if (watchdog) CloseHandle(watchdog);
    if (!stopped || !guardStopped) {
        MessageBoxW(nullptr, L"停止请求已发出，但进程尚未确认退出。请查看任务管理器或日志。",
            L"输入法同步停止状态", MB_OK | MB_ICONWARNING); return 2;
    }
    return 0;
}
