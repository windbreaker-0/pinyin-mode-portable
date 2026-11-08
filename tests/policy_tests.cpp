#include "policy.h"
#include <cstdio>
#include <cstdlib>
void check(bool ok, const char* message) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
int main() {
    using M = ime::Mode;
    Policy p;
    p.enabled = true;
    p.context(1000);
    check(!p.observe(M::Native, true, 1001) && p.desired == M::Unknown,
        "startup never arms synchronization from the initial mode");
    p.manual(1010);
    check(p.observe(M::Alphanumeric, true, 1011), "first explicit gesture seeds intent");
    p.context(2000);
    p.observe(M::Native, true, 2800);
    check(p.desired == M::Alphanumeric, "late app drift must not become intent");
    check(!p.unexplained_change(M::Native, true, false, 2800), "focus settling still permits restoration");
    check(p.unexplained_change(M::Native, true, false, 3300), "missed shortcut later pauses instead of locking mode");
    check(p.restore(M::Native, true, false, 2800), "restore English after focus");
    check(!p.restore(M::Native, false, false, 2800), "unreadable target cannot be written");
    check(!p.restore(M::Native, true, true, 2800), "do not fight a held modifier");
    p.manual(2810);
    p.observe(M::Native, true, 2900);
    check(p.desired == M::Native, "manual gesture immediately after focus is accepted");
    check(!p.restore(M::Alphanumeric, true, false, 2900), "do not write during manual settling");
    p.context(4000);
    check(p.restore(M::Alphanumeric, true, false, 4100), "restore Chinese in reverse direction");
    p.attempts = 5;
    check(!p.restore(M::Alphanumeric, true, false, 4500), "failed target has bounded retries");
    p.observe(M::Alphanumeric, true, 9000);
    check(p.desired == M::Native, "failure never silently changes user intent");
    p.enabled = false;
    p.attempts = 0;
    check(!p.restore(M::Alphanumeric, true, false, 10000), "diagnostic mode never writes");
    p.manual(10100);
    p.context(10150);
    p.observe(M::Alphanumeric, true, 10200);
    check(p.desired == M::Native, "manual permission must not leak into another context");
    check(!is_mode_gesture(true, false, false, false, true), "Shift+Space is not this user's gesture");
    check(!is_mode_gesture(true, false, false, false, false), "bare Shift or capital letter is not a gesture");
    check(is_mode_gesture(false, true, false, false, true), "Ctrl+Space accepts intent");
    check(!is_mode_gesture(true, true, false, false, true), "Ctrl+Shift+Space is not this user's gesture");
    check(pinyin_conversion(M::Alphanumeric, 0x401) == 0,
        "Pinyin English must match manual exact zero, not retained 0x400");
    check(pinyin_conversion(M::Native, 0x408) == 0x409,
        "Chinese restoration preserves the other existing flags");
    p.enabled = true;
    p.context(20000);
    p.suspend_context();
    check(!p.restore(M::Alphanumeric, true, false, 20100), "rejected context is left alone");
    check(p.enabled, "one rejected context must not disable global synchronization");
    p.context(21000);
    check(p.restore(M::Alphanumeric, true, false, 21100), "next input context automatically resumes synchronization");
    p.suspend_context();
    p.manual(21110);
    check(p.restore(M::Alphanumeric, true, false, 21500), "explicit gesture can rearm a suspended context");
    check(is_capture_overlay(L"Snipaste.exe", L"Qt624QWindowToolSaveBits"), "known capture overlay is skipped");
    check(!is_capture_overlay(L"snipaste.exe", L"Qt624QWindow"), "Snipaste normal windows remain eligible");
    check(!is_capture_overlay(L"other.exe", L"Qt624QWindowToolSaveBits"), "other Qt programs are not blanket excluded");
    std::puts("PASS: intent-policy (28 checks)");
}
