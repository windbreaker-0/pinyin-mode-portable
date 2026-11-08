// One bounded, reversible comparison in the current browser/Codex context.
// Refuses IDEA/other applications, changing focus, or an unreadable initial mode.
#include <windows.h>
#include <filesystem>
#include <cstdio>
#include "ime_state.h"
#include "ime_interop.h"
int main() {
    HWND top = GetForegroundWindow();
    DWORD pid{}; DWORD tid = GetWindowThreadProcessId(top, &pid);
    wchar_t path[32768]{}; DWORD n = 32768;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    bool ok = p && QueryFullProcessImageNameW(p, 0, path, &n);
    if (p) CloseHandle(p);
    const auto name = std::filesystem::path(path).filename().wstring();
    if (!ok || (_wcsicmp(name.c_str(), L"ChatGPT.exe") && _wcsicmp(name.c_str(), L"msedge.exe"))) {
        std::puts("SKIPPED: foreground is not Codex/Edge"); return 77;
    }
    GUITHREADINFO g{sizeof(GUITHREADINFO)};
    HWND focus = GetGUIThreadInfo(tid, &g) && g.hwndFocus ? g.hwndFocus : top;
    auto before = ime::query_state(focus);
    std::printf("BEFORE valid=%d open=%d bits=0x%lX\n", before.valid, before.open, before.conversion);
    if (!before.valid || GetForegroundWindow() != top) {
        std::puts("SKIPPED: requires unchanged focus and a readable mode"); return 77;
    }
    const DWORD alternate = before.mode == ime::Mode::Native ? 0 : 0x401;
    bool sent = ime::interop::write_conversion(focus, alternate);
    std::printf("ALTERNATE bits=0x%lX sent=%d\n", alternate, sent);
    bool stable = sent;
    for (unsigned delay : {0u, 100u, 250u, 350u}) {
        Sleep(delay);
        auto after = ime::query_state(focus);
        bool same = GetForegroundWindow() == top;
        std::printf("AFTER +%u ms valid=%d open=%d bits=0x%lX same-focus=%d\n",
            delay, after.valid, after.open, after.conversion, same);
        stable &= after.valid && after.mode != before.mode && same;
        if (!same) break;
    }
    const bool restored = ime::interop::write_conversion(focus, before.conversion);
    bool restoredStable = restored;
    for (unsigned delay : {0u, 100u, 250u, 350u}) {
        Sleep(delay);
        const auto final = ime::query_state(focus);
        std::printf("RESTORE +%u ms sent=%d valid=%d open=%d bits=0x%lX\n",
            delay, restored, final.valid, final.open, final.conversion);
        restoredStable &= final.valid && final.mode == before.mode;
    }
    std::printf("RESULT alternate-stable=%d restore-stable=%d typing-UNVERIFIED\n", stable, restoredStable);
    return stable && restoredStable ? 0 : 1;
}
