#pragma once
#include "ime_state.h"
inline bool is_mode_gesture(bool shift, bool ctrl, bool alt, bool win, bool space) {
    return space && ctrl && !shift && !alt && !win;
}
inline DWORD pinyin_conversion(ime::Mode desired, DWORD current) {
    // On this machine a deliberate Ctrl+Space produces exactly zero in English.
    // Retaining 0x400 from Chinese caused the TSF state to revert on next poll.
    return desired == ime::Mode::Alphanumeric ? 0 : current | DWORD(1);
}
// No timing-based promotion of an unsolicited change into user intent.
// Only a confirmed toggle gesture opens an adoption window. After exhaustion
// the caller reports a failure instead of replacing the user's desired mode.
struct Policy {
    ime::Mode desired{ime::Mode::Unknown};
    unsigned long long manualUntil{};
    unsigned long long contextSince{};
    unsigned attempts{};
    bool enabled{};
    void context(unsigned long long now) {
        contextSince = now; attempts = 0; manualUntil = 0;
    }
    void manual(unsigned long long now) { manualUntil = now + 350; attempts = 0; }
    bool observe(ime::Mode mode, bool valid, unsigned long long now) {
        if (!valid || mode == ime::Mode::Unknown) return false;
        if (manualUntil && now <= manualUntil) {
            bool changed = desired != mode;
            desired = mode;
            return changed;
        }
        return false;
    }
    bool restore(ime::Mode actual, bool valid, bool modifierHeld,
                 unsigned long long now) const {
        return enabled && valid && actual != ime::Mode::Unknown &&
            desired != ime::Mode::Unknown && actual != desired &&
            !modifierHeld && now > manualUntil &&
            now >= contextSince + 80 && attempts < 5;
    }
    bool unexplained_change(ime::Mode actual, bool valid, bool modifierHeld,
                            unsigned long long now) const {
        return enabled && valid && !modifierHeld &&
            desired != ime::Mode::Unknown && actual != ime::Mode::Unknown &&
            actual != desired && now > manualUntil && now >= contextSince + 1200;
    }
};
