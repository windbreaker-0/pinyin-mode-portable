// Local diagnostic adaptation of ImeModePersistence (MIT).
// No registry/settings writes, persistence, elevation, text capture or injection.
#include <windows.h>
#include <shellapi.h>
#include <imm.h>
#include <filesystem>
#include <string>
#include <cstdio>
#include <cstdarg>
#include <share.h>
#include <atomic>
#include "ime_state.h"
#include "ime_interop.h"
#include "policy.h"

namespace {
constexpr wchar_t kClass[] = L"PinyinModePortable.LocalTest.01";
constexpr UINT kTray = WM_APP + 1, kManual = WM_APP + 2;
constexpr UINT kKeyDiagnostic = WM_APP + 3;
constexpr UINT kToggle = 100, kEnglish = 101, kChinese = 102,
    kReapply = 103, kLog = 104, kExit = 105;
HWND window{};
HHOOK keyboardHook{};
HANDLE hookThread{}, hookReady{};
DWORD hookThreadId{};
FILE* logfile{};
std::filesystem::path logpath;
Policy policy;
std::atomic<bool> shiftHeld{}, ctrlHeld{}, altHeld{}, winHeld{};
bool spaceGesture{};
bool forceApply{};
bool skipContext{};
unsigned long long nextWrite{};
DWORD selfPid{};
HWND previousTop{}, previousFocus{};
HKL previousLayout{};
std::wstring previousSnapshot;
NOTIFYICONDATAW tray{sizeof(NOTIFYICONDATAW)};
bool trayAdded{};
const wchar_t* mode(ime::Mode m) {
    return m == ime::Mode::Native ? L"Chinese" :
        m == ime::Mode::Alphanumeric ? L"English" : L"Unknown";
}
void log(const wchar_t* fmt, ...) {
    if (!logfile || _ftelli64(logfile) > 5 * 1024 * 1024) return;
    SYSTEMTIME t{}; GetLocalTime(&t);
    std::fwprintf(logfile, L"%02u:%02u:%02u.%03u ", t.wHour, t.wMinute,
        t.wSecond, t.wMilliseconds);
    va_list ap; va_start(ap, fmt); std::vfwprintf(logfile, fmt, ap); va_end(ap);
    std::fwprintf(logfile, L"\n"); std::fflush(logfile);
}
bool open_log() {
    wchar_t executable[32768]{};
    GetModuleFileNameW(nullptr, executable, 32768);
    auto folder = std::filesystem::path(executable).parent_path().parent_path() / L"logs";
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    SYSTEMTIME t{}; GetLocalTime(&t);
    wchar_t name[128]{};
    swprintf_s(name, L"session-%04u%02u%02u-%02u%02u%02u-%lu.log",
        t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, GetCurrentProcessId());
    logpath = folder / name;
    logfile = _wfsopen(logpath.c_str(), L"wt, ccs=UTF-8", _SH_DENYNO);
    return logfile != nullptr;
}
std::wstring process_name(HWND hwnd) {
    DWORD pid{}; GetWindowThreadProcessId(hwnd, &pid);
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    wchar_t path[32768]{}; DWORD n = 32768;
    bool ok = h && QueryFullProcessImageNameW(h, 0, path, &n);
    if (h) CloseHandle(h);
    return ok ? std::filesystem::path(path).filename().wstring() : L"unreadable";
}
bool excluded(HWND hwnd) {
    DWORD pid{}; GetWindowThreadProcessId(hwnd, &pid);
    if (!hwnd || pid == selfPid) return true;
    wchar_t cls[256]{}; GetClassNameW(hwnd, cls, 256);
    return wcscmp(cls, L"Shell_TrayWnd") == 0 ||
        wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0 ||
        wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0;
}
HWND focus_of(HWND top) {
    GUITHREADINFO g{sizeof(GUITHREADINFO)};
    DWORD tid = GetWindowThreadProcessId(top, nullptr);
    return tid && GetGUIThreadInfo(tid, &g) && g.hwndFocus ? g.hwndFocus : top;
}
void update_tray() {
    if (!trayAdded) return;
    swprintf_s(tray.szTip, L"拼音模式测试：%s；目标 %s",
        policy.enabled ? (policy.contextSuspended ? L"当前窗口暂缓" : L"同步开启") : L"只读诊断", mode(policy.desired));
    Shell_NotifyIconW(NIM_MODIFY, &tray);
}
// The hook inspects only shortcut/control events, never stores text and never
// consumes a key. This user's gesture is Ctrl+Space; bare Shift and capital
// letters/symbols do not grant permission to adopt a new global mode.
LRESULT CALLBACK keyboard(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION) {
        auto* k = reinterpret_cast<KBDLLHOOKSTRUCT*>(l);
        if (!(k->flags & LLKHF_INJECTED)) {
            bool down = w == WM_KEYDOWN || w == WM_SYSKEYDOWN;
            bool up = w == WM_KEYUP || w == WM_SYSKEYUP;
            DWORD vk = k->vkCode;
            bool shift = vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_SHIFT;
            bool ctrl = vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_CONTROL;
            bool alt = vk == VK_LMENU || vk == VK_RMENU || vk == VK_MENU;
            bool win = vk == VK_LWIN || vk == VK_RWIN;
            if (ctrl) ctrlHeld = down;
            if (alt) altHeld = down;
            if (win) winHeld = down;
            if (shift) shiftHeld = down;
            if (down && is_mode_gesture(shiftHeld, ctrlHeld, altHeld, winHeld, vk == VK_SPACE)) {
                spaceGesture = true;
                PostMessageW(window, kManual, 0,
                    reinterpret_cast<LPARAM>(GetForegroundWindow()));
            } else if (up && vk == VK_SPACE && spaceGesture) {
                spaceGesture = false;
                PostMessageW(window, kManual, 0,
                    reinterpret_cast<LPARAM>(GetForegroundWindow()));
            } else if (down) {
                if (vk == VK_SPACE && winHeld)
                    PostMessageW(window, kManual, 1,
                        reinterpret_cast<LPARAM>(GetForegroundWindow()));
            }
        }
        // Only modifier/space events; never letters, numbers, text or titles.
        // Include injected flags in diagnosis: keyboard remappers/remote input
        // may produce these, so silently discarding them hides the actual cause.
        const auto* diagnostic = reinterpret_cast<KBDLLHOOKSTRUCT*>(l);
        const DWORD key = diagnostic->vkCode;
        if (key == VK_SHIFT || key == VK_LSHIFT || key == VK_RSHIFT ||
            key == VK_CONTROL || key == VK_LCONTROL || key == VK_RCONTROL ||
            key == VK_MENU || key == VK_LMENU || key == VK_RMENU ||
            key == VK_LWIN || key == VK_RWIN || key == VK_SPACE) {
            const bool keyUp = w == WM_KEYUP || w == WM_SYSKEYUP;
            PostMessageW(window, kKeyDiagnostic, key | (keyUp ? 0x10000u : 0),
                static_cast<LPARAM>(diagnostic->flags));
        }
    }
    return CallNextHookEx(keyboardHook, code, w, l);
}
DWORD WINAPI observe_keyboard(void*) {
    // A dedicated message loop never waits on a foreign window's IME. Keeping
    // the low-level hook out of the polling thread avoids its silent removal
    // when IME calls or file I/O stall that thread.
    MSG msg{};
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard, GetModuleHandleW(nullptr), 0);
    SetEvent(hookReady);
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (keyboardHook) UnhookWindowsHookEx(keyboardHook);
    return 0;
}
void tick() {
    HWND top = GetForegroundWindow();
    if (excluded(top)) return;
    HWND focus = focus_of(top);
    DWORD tid = GetWindowThreadProcessId(focus, nullptr);
    HKL layout = GetKeyboardLayout(tid);
    auto now = GetTickCount64();
    bool changed = top != previousTop || focus != previousFocus || layout != previousLayout;
    if (changed) {
        previousTop = top; previousFocus = focus; previousLayout = layout;
        policy.context(now); nextWrite = now + 80; forceApply = false;
        wchar_t cls[256]{}; GetClassNameW(focus, cls, 256);
        const auto executable = process_name(top);
        skipContext = is_capture_overlay(executable.c_str(), cls);
        log(L"CONTEXT app=%s top=%p focus=%p tid=%lu class=%s hkl=%p",
            executable.c_str(), top, focus, tid, cls, layout);
        if (skipContext) log(L"SKIP screenshot capture overlay; keep the global user target for the next input context");
        update_tray();
    }
    if (skipContext) return;
    // A plain English layout and other languages remain under Windows control.
    if (LOWORD(reinterpret_cast<ULONG_PTR>(layout)) != 0x0804) return;
    const auto s = ime::query_state(focus);
    const auto outer = focus == top ? s : ime::query_state(top);
    wchar_t snapshot[512]{};
    swprintf_s(snapshot, L"focus valid=%d open=%d conv=0x%lX mode=%s; top valid=%d open=%d conv=0x%lX mode=%s",
        s.valid, s.open, s.conversion, mode(s.mode), outer.valid, outer.open,
        outer.conversion, mode(outer.mode));
    if (previousSnapshot != snapshot || changed) {
        log(L"READ %s", snapshot); previousSnapshot = snapshot;
    }
    if (policy.observe(s.mode, s.valid, now)) {
        log(L"INTENT desired=%s reason=initial-or-explicit-shortcut", mode(policy.desired));
        update_tray();
    }
    if (!policy.enabled || !s.valid || top != GetForegroundWindow() ||
        focus != focus_of(top)) return;
    bool modifiers = shiftHeld || ctrlHeld || altHeld || winHeld;
    if (policy.unexplained_change(s.mode, s.valid, modifiers, now)) {
        // A target rejecting IME input must not disable all other applications.
        // Keep this context alone until focus changes or an explicit gesture.
        policy.suspend_context();
        log(L"CONTEXT_SUSPENDED unrecognized or rejected mode change; no more writes here; other input contexts remain enabled");
        update_tray();
        return;
    }
    bool shouldWrite = policy.restore(s.mode, s.valid, modifiers, now) ||
        (forceApply && !modifiers && now > policy.manualUntil);
    if (!shouldWrite || now < nextWrite) return;
    // Match the user's observed Pinyin transition: English is exactly 0.
    // The earlier preserved 0x400 was immediately undone by this TSF IME.
    DWORD bits = pinyin_conversion(policy.desired, s.conversion);
    bool openSent = true;
    if (policy.desired == ime::Mode::Native && !s.open)
        openSent = ime::interop::write_open(focus, true);
    bool sent = openSent && ime::interop::write_conversion(focus, bits);
    DWORD error = GetLastError();
    ++policy.attempts; forceApply = false; nextWrite = now + 200;
    auto after = ime::query_state(focus);
    log(L"WRITE attempt=%u desired=%s sent=%d error=%lu readback=%s valid=%d open=%d conv=0x%lX; typing-UNVERIFIED",
        policy.attempts, mode(policy.desired), sent, error, mode(after.mode),
        after.valid, after.open, after.conversion);
    if (policy.attempts == 5 && (!after.valid || after.mode != policy.desired))
        log(L"FAILED bounded retries exhausted; retaining user intent; wait for context change or explicit reapply");
}
void menu(HWND hwnd) {
    HMENU m = CreatePopupMenu();
    std::wstring title = L"模式目标：" + std::wstring(mode(policy.desired));
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, title.c_str());
    AppendMenuW(m, MF_STRING | (policy.enabled ? MF_CHECKED : 0), kToggle, L"跨窗口同步（开启后先按 Ctrl+空格选择模式）");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, kEnglish, L"主动选择英文并开启同步");
    AppendMenuW(m, MF_STRING, kChinese, L"主动选择中文并开启同步");
    AppendMenuW(m, MF_STRING, kReapply, L"重新应用目标模式（诊断用途）");
    AppendMenuW(m, MF_STRING, kLog, L"在资源管理器中定位日志");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, kExit, L"退出（停止同步）");
    POINT p{}; GetCursorPos(&p); SetForegroundWindow(hwnd);
    UINT cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON,
        p.x, p.y, 0, hwnd, nullptr);
    DestroyMenu(m);
    if (cmd) PostMessageW(hwnd, WM_COMMAND, cmd, 0);
    PostMessageW(hwnd, WM_NULL, 0, 0);
}
LRESULT CALLBACK wndproc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    if (message == kKeyDiagnostic) {
        log(L"KEY-CONTROL vk=0x%02X %s flags=0x%lX injected=%d",
            static_cast<unsigned>(w & 0xffff), (w & 0x10000) ? L"up" : L"down",
            static_cast<DWORD>(l), (l & LLKHF_INJECTED) != 0);
        return 0;
    }
    if (message == WM_TIMER) { tick(); return 0; }
    if (message == kManual) {
        HWND source = reinterpret_cast<HWND>(l);
        if (source == GetForegroundWindow() && !excluded(source)) {
            HWND focus = focus_of(source);
            if (source != previousTop || focus != previousFocus) tick();
            policy.manual(GetTickCount64());
            log(L"GESTURE %s; accepting resulting mode for this context", w ? L"Win+Space" : L"Ctrl+Space");
        }
        return 0;
    }
    if (message == kTray && (l == WM_RBUTTONUP || l == WM_LBUTTONDBLCLK)) {
        menu(hwnd); return 0;
    }
    if (message == WM_COMMAND) {
        UINT cmd = LOWORD(w);
        if (cmd == kToggle) {
            if (!keyboardHook) return 0;
            policy.enabled = !policy.enabled;
            policy.desired = ime::Mode::Unknown;
            policy.manualUntil = 0;
            policy.attempts = 0;
        } else if (cmd == kEnglish || cmd == kChinese) {
            if (!keyboardHook) return 0;
            policy.desired = cmd == kEnglish ? ime::Mode::Alphanumeric : ime::Mode::Native;
            policy.enabled = true; policy.attempts = 0; policy.manualUntil = 0;
        } else if (cmd == kReapply) {
            if (policy.enabled && policy.desired != ime::Mode::Unknown) {
                policy.contextSuspended = false;
                policy.attempts = 0; forceApply = true;
            }
        } else if (cmd == kLog) {
            std::wstring args = L"/select,\"" + logpath.wstring() + L"\"";
            ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
        } else if (cmd == kExit) { DestroyWindow(hwnd); return 0; }
        log(L"COMMAND id=%u enabled=%d desired=%s", cmd, policy.enabled, mode(policy.desired));
        update_tray(); return 0;
    }
    if (message == WM_CLOSE) { DestroyWindow(hwnd); return 0; }
    if (message == WM_DESTROY) {
        KillTimer(hwnd, 1);
        if (trayAdded) Shell_NotifyIconW(NIM_DELETE, &tray);
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, message, w, l);
}
}
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int) {
    if (wcsstr(commandLine, L"--stop")) {
        if (auto h = FindWindowW(kClass, nullptr)) PostMessageW(h, WM_CLOSE, 0, 0);
        return 0;
    }
    if (FindWindowW(kClass, nullptr)) return 2;
    selfPid = GetCurrentProcessId();
    if (!open_log()) return 3;
    bool snapshotOnly = wcsstr(commandLine, L"--snapshot") != nullptr;
    const bool noTray = wcsstr(commandLine, L"--show-tray") == nullptr ||
        wcsstr(commandLine, L"--no-tray") != nullptr;
    // Even --sync waits for an explicit Ctrl+Space before there is any target.
    policy.enabled = wcsstr(commandLine, L"--sync") != nullptr && !snapshotOnly;
    log(L"START version=0.2.3 enabled=%d target=Unknown (waiting for Ctrl+Space) logs=%s; no registry/autostart; upstream=3a6d311",
        policy.enabled, logpath.c_str());
    if (snapshotOnly) { tick(); std::fclose(logfile); return 0; }
    WNDCLASSW wc{}; wc.hInstance = instance; wc.lpfnWndProc = wndproc; wc.lpszClassName = kClass;
    if (!RegisterClassW(&wc)) { std::fclose(logfile); return 4; }
    window = CreateWindowExW(WS_EX_TOOLWINDOW, kClass, L"拼音模式便携测试", 0,
        0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (!window) { std::fclose(logfile); return 5; }
    tray.hWnd = window; tray.uID = 1;
    tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP; tray.uCallbackMessage = kTray;
    tray.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(tray.szTip, L"拼音模式便携测试（只读诊断）");
    if (!noTray) {
        trayAdded = Shell_NotifyIconW(NIM_ADD, &tray) != FALSE;
        if (!trayAdded) {
            log(L"ERROR cannot create exit tray icon; refusing to remain resident");
            DestroyWindow(window); std::fclose(logfile); return 6;
        }
    }
    log(L"TRAY registered=%d; hidden-mode=%d", trayAdded, noTray);
    hookReady = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (hookReady) {
        hookThread = CreateThread(nullptr, 0, observe_keyboard, nullptr, 0, &hookThreadId);
        if (hookThread) WaitForSingleObject(hookReady, 2000);
    }
    log(L"HOOK passive-shortcut-observer installed=%d; text is never logged", keyboardHook != nullptr);
    if (!keyboardHook) policy.enabled = false;
    update_tray(); SetTimer(window, 1, 50, nullptr);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (hookThread) {
        PostThreadMessageW(hookThreadId, WM_QUIT, 0, 0);
        WaitForSingleObject(hookThread, 2000);
        CloseHandle(hookThread);
    }
    if (hookReady) CloseHandle(hookReady);
    log(L"STOP all synchronization stopped"); std::fclose(logfile);
    return 0;
}
