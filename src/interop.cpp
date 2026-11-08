// Adapted from mangokingTW/ImeModePersistence, MIT, Mango Yen (2026).
// This diagnostic build has no elevation/helper IPC and always addresses the
// actual focus window supplied by the caller. A successful send is not proof
// of effective typing state: both the API result and human typing need checking.
#include "ime_interop.h"
#include <imm.h>

namespace ime::interop {
namespace {
bool send(HWND hwnd, WPARAM cmd, LPARAM value, DWORD_PTR& result) {
    result = 0;
    if (!hwnd || !IsWindow(hwnd) || !has_ime(hwnd)) return false;
    HWND im = ImmGetDefaultIMEWnd(hwnd);
    if (!im || !IsWindow(im)) return false;
    SetLastError(ERROR_SUCCESS);
    return SendMessageTimeoutW(im, WM_IME_CONTROL, cmd, value,
        SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT | SMTO_BLOCK, 40, &result) != 0;
}
}
void set_focus_child_targeting(bool) {}
bool has_ime(HWND hwnd) {
    DWORD tid = GetWindowThreadProcessId(hwnd, nullptr);
    return tid && ImmIsIME(GetKeyboardLayout(tid));
}
Conversion read(HWND hwnd) {
    Conversion s;
    DWORD_PTR open{}, bits{};
    if (send(hwnd, 5 /*IMC_GETOPENSTATUS*/, 0, open) &&
        send(hwnd, 1 /*IMC_GETCONVERSIONMODE*/, 0, bits)) {
        s.valid = true; s.open = open != 0; s.bits = static_cast<DWORD>(bits);
    }
    return s;
}
bool write_open(HWND hwnd, bool open) {
    DWORD_PTR r{};
    return send(hwnd, 6 /*IMC_SETOPENSTATUS*/, open ? TRUE : FALSE, r);
}
bool write_conversion(HWND hwnd, DWORD bits) {
    DWORD_PTR r{};
    return send(hwnd, 2 /*IMC_SETCONVERSIONMODE*/, bits, r);
}
}
