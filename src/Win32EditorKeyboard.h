#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Win32Vcl.h"
#include "pluginterfaces/base/keycodes.h"
#include <array>
#include <cstdint>
#include <cstdio>

namespace flbr {

namespace vclShortcut {

struct KeyMessage {
    uint32_t msg;
    uint32_t msgFiller;
    uint16_t charCode;
    uint16_t unused[3];
    uint32_t keyData;
    uint32_t keyFiller;
    intptr_t result;
};
static_assert(sizeof(KeyMessage) == 32, "Delphi Win64 TWMKey layout");

inline bool invokeMenuShortCut(uintptr_t menu, UINT vk, LPARAM data) {
    if (!vcl::inheritsFrom(menu, "TMenu")) return false;
    const uintptr_t fn = vcl::dynamicMethod(menu, 0xFFEF /* TMenu.IsShortCut */);
    if (!fn) return false;
    KeyMessage msg{};
    msg.msg = 0xBD00; // CN_KEYDOWN
    msg.charCode = static_cast<uint16_t>(vk);
    msg.keyData = static_cast<uint32_t>(data);
    using Fn = uint8_t(__fastcall*)(void*, KeyMessage*);
    return reinterpret_cast<Fn>(fn)(reinterpret_cast<void*>(menu), &msg) != 0;
}

inline bool invokeFormShortCut(uintptr_t form, UINT vk, LPARAM data) {
    if (!vcl::inheritsFrom(form, "TCustomForm")) return false;
    const uintptr_t fn = vcl::dynamicMethod(form, 0xFFA2 /* TCustomForm.IsShortCut */);
    if (!fn) return false;
    KeyMessage msg{};
    msg.msg = 0xBD00;
    msg.charCode = static_cast<uint16_t>(vk);
    msg.keyData = static_cast<uint32_t>(data);
    using Fn = uint8_t(__fastcall*)(void*, KeyMessage*);
    return reinterpret_cast<Fn>(fn)(reinterpret_cast<void*>(form), &msg) != 0;
}

// Win32 VCL skips TQuickPopupMenu.IsShortCut because custom-drawn menus have WindowHandle == 0.
inline bool dispatch(HWND hwnd, UINT vk, LPARAM data) {
    uintptr_t component = vcl::fromHwnd(hwnd);
    if (!component) return false;
    std::array<uintptr_t, 16> seenMenus{};
    size_t menuCount = 0;
    auto tryMenu = [&](uintptr_t menu) -> bool {
        if (!menu) return false;
        for (size_t i = 0; i < menuCount; ++i)
            if (seenMenus[i] == menu) return false;
        if (menuCount < seenMenus.size()) seenMenus[menuCount++] = menu;
        return invokeMenuShortCut(menu, vk, data);
    };

    for (int depth = 0; component && depth < 12; ++depth, component = vcl::owner(component)) {
        if (tryMenu(vcl::popupMenu(component)) ||
            tryMenu(vcl::publishedField(component, "WAVOptionsMenu")) ||
            tryMenu(vcl::publishedField(component, "EnvOptionsMenu")))
            return true;
        if (invokeFormShortCut(component, vk, data)) return true;
    }
    return false;
}

} // namespace vclShortcut

class Win32EditorKeyboard {
public:
    static UINT virtualKey(Steinberg::char16 key, Steinberg::int16 keyCode) {
        using namespace Steinberg;
        static constexpr UINT keys[] = {
            0, VK_BACK, VK_TAB, VK_CLEAR, VK_RETURN, VK_PAUSE, VK_ESCAPE, VK_SPACE,
            VK_NEXT, VK_END, VK_HOME, VK_LEFT, VK_UP, VK_RIGHT, VK_DOWN, VK_PRIOR, VK_NEXT,
            VK_SELECT, VK_PRINT, VK_RETURN, VK_SNAPSHOT, VK_INSERT, VK_DELETE, VK_HELP,
            VK_NUMPAD0, VK_NUMPAD1, VK_NUMPAD2, VK_NUMPAD3, VK_NUMPAD4,
            VK_NUMPAD5, VK_NUMPAD6, VK_NUMPAD7, VK_NUMPAD8, VK_NUMPAD9,
            VK_MULTIPLY, VK_ADD, VK_SEPARATOR, VK_SUBTRACT, VK_DECIMAL, VK_DIVIDE,
            VK_F1, VK_F2, VK_F3, VK_F4, VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10, VK_F11, VK_F12,
            VK_NUMLOCK, VK_SCROLL, VK_SHIFT, VK_CONTROL, VK_MENU, VK_OEM_PLUS, VK_APPS,
            VK_MEDIA_PLAY_PAUSE, VK_MEDIA_STOP, VK_MEDIA_PREV_TRACK, VK_MEDIA_NEXT_TRACK,
            VK_VOLUME_UP, VK_VOLUME_DOWN, VK_F13, VK_F14, VK_F15, VK_F16, VK_F17, VK_F18,
            VK_F19, VK_F20, VK_F21, VK_F22, VK_F23, VK_F24, VK_LWIN
        };
        static_assert(sizeof(keys) / sizeof(keys[0]) == KEY_SUPER + 1);
        if (keyCode >= VKEY_FIRST_CODE && keyCode <= VKEY_LAST_CODE) return keys[keyCode];
        if (keyCode >= VKEY_FIRST_ASCII && keyCode <= VKEY_FIRST_ASCII + 'Z' - '0') {
            const auto character = VirtualKeyCodeToChar(static_cast<uint8>(keyCode));
            if ((character >= '0' && character <= '9') || (character >= 'A' && character <= 'Z'))
                return static_cast<UINT>(character);
        }
        if (!key) return 0;
        if (key <= 26) return 'A' + key - 1;
        const SHORT mapped = VkKeyScanW(static_cast<WCHAR>(key));
        return mapped == -1 ? 0 : LOBYTE(mapped);
    }

    bool keyDown(HWND container, Steinberg::char16 key, Steinberg::int16 keyCode,
                 Steinberg::int16 modifiers, bool wantsKeyboard = false,
                 HWND fallbackTarget = nullptr) {
        return keyDownVk(container, virtualKey(key, keyCode), key, keyCode, modifiers,
                         wantsKeyboard, fallbackTarget);
    }

    bool keyDownVk(HWND container, UINT vk, Steinberg::char16 key, Steinberg::int16 keyCode,
                   Steinberg::int16 modifiers, bool wantsKeyboard = false,
                   HWND fallbackTarget = nullptr) {
        if (!container || vk >= m_targets.size()) return false;
        HWND focused = GetFocus();
        if (!focused || !IsChild(container, focused)) {
            if (fallbackTarget && IsChild(container, fallbackTarget)) focused = fallbackTarget;
            else return false;
        }
        if (!vk || (modifiers & Steinberg::kControlKey)) return false;
        Modifiers state(modifiers);
        if (!state.applied) return false;
        const bool system = (modifiers & Steinberg::kAlternateKey) != 0;
        const UINT message = system ? WM_SYSKEYDOWN : WM_KEYDOWN;
        const LPARAM data = keyData(vk, keyCode, modifiers) |
            (m_targets[vk].window ? LPARAM(1) << 30 : 0);
        const bool ctrlPlain = (modifiers & Steinberg::kCommandKey) &&
            !(modifiers & (Steinberg::kAlternateKey | Steinberg::kShiftKey));
        if (ctrlPlain && (vk == 'A' || vk == 'C' || vk == 'V' || vk == 'X' || vk == 'Z' || vk == 'Y') &&
            (SendMessageW(focused, WM_GETDLGCODE, vk, 0) & DLGC_HASSETSEL)) {
            // Edit and RichEdit disagree about handling Ctrl keys in WM_KEYDOWN versus WM_CHAR.
            if (vk == 'A') SendMessageW(focused, EM_SETSEL, 0, -1);
            else if (vk == 'Z') SendMessageW(focused, WM_UNDO, 0, 0);
            else if (vk == 'Y') SendMessageW(focused, WM_USER + 84 /* EM_REDO */, 0, 0);
            else SendMessageW(focused, vk == 'C' ? WM_COPY : vk == 'X' ? WM_CUT : WM_PASTE, 0, 0);
            m_targets[vk] = {focused, false, system};
            return true;
        }
        const bool maybeShortcut = (modifiers & (Steinberg::kCommandKey | Steinberg::kAlternateKey)) != 0 ||
            vk == VK_DELETE || vk == VK_INSERT || (vk >= VK_F1 && vk <= VK_F24);
        if (maybeShortcut) {
            // Embedded VCL forms do not have their own application message loop, and Win32 VCL
            // skips TQuickPopupMenu.IsShortCut because custom popup menus lack an HMENU.
            for (HWND target = focused; target && target != container; target = GetParent(target)) {
                if (SendMessageW(target, 0xb044 /* CM_ISSHORTCUT */, vk, data) ||
                    vclShortcut::dispatch(target, vk, data)) {
                    m_targets[vk] = {target, false, system};
                    return true;
                }
            }
        }
        // VCL's reflected key message runs native shortcut processing and reports consumption.
        // Edison puts this handler on the wrapper above its focused audio editor.
        for (HWND target = focused; target && target != container; target = GetParent(target)) {
            if (SendMessageW(target, kNativeBase + message, vk, data)) {
                m_targets[vk] = {target, false, system};
                return true;
            }
        }
        // Raw input belongs to the editor only while it requests keyboard ownership.
        if (wantsKeyboard) {
            m_targets[vk] = {focused, true, system};
            SendMessageW(focused, message, vk, data);
            if (IsChild(container, focused) && key &&
                !(modifiers & (Steinberg::kCommandKey | Steinberg::kAlternateKey)) &&
                !SendMessageW(focused, kNativeBase + WM_CHAR, key, data))
                SendMessageW(focused, WM_CHAR, key, data);
            return true;
        }
        return m_targets[vk].window != nullptr;
    }

    bool keyUp(HWND container, Steinberg::char16 key, Steinberg::int16 keyCode,
               Steinberg::int16 modifiers) {
        return keyUpVk(container, virtualKey(key, keyCode), keyCode, modifiers);
    }

    bool keyUpVk(HWND container, UINT vk, Steinberg::int16 keyCode,
                 Steinberg::int16 modifiers) {
        if (!vk || vk >= m_targets.size()) return false;
        const auto target = m_targets[vk];
        m_targets[vk] = {};
        if (!container || !target.window || !IsChild(container, target.window)) return false;
        Modifiers state(modifiers);
        if (!state.applied) return false;
        const UINT message = target.system ? WM_SYSKEYUP : WM_KEYUP;
        const LPARAM data = keyData(vk, keyCode, modifiers) | (LPARAM(1) << 30) | (LPARAM(1) << 31);
        if (!SendMessageW(target.window, kNativeBase + message, vk, data) && target.raw &&
            IsChild(container, target.window))
            SendMessageW(target.window, message, vk, data);
        return true;
    }

    void reset() { m_targets.fill({}); }

private:
    static constexpr UINT kNativeBase = 0xbc00;

    static LPARAM keyData(UINT vk, Steinberg::int16 keyCode, Steinberg::int16 modifiers) {
        const UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
        const bool extended = (scan & 0xff00) || keyCode == Steinberg::KEY_ENTER ||
            vk == VK_INSERT || vk == VK_DELETE || vk == VK_HOME || vk == VK_END ||
            vk == VK_PRIOR || vk == VK_NEXT || vk == VK_LEFT || vk == VK_RIGHT ||
            vk == VK_UP || vk == VK_DOWN || vk == VK_DIVIDE || vk == VK_NUMLOCK ||
            vk == VK_SNAPSHOT || vk == VK_LWIN || vk == VK_APPS;
        return 1 | (LPARAM(scan & 0xff) << 16) |
            (extended ? LPARAM(1) << 24 : 0) |
            (modifiers & Steinberg::kAlternateKey ? LPARAM(1) << 29 : 0);
    }

    struct Modifiers {
        std::array<BYTE, 256> previous{};
        bool applied = false;

        explicit Modifiers(Steinberg::int16 modifiers) {
            if (!GetKeyboardState(previous.data())) {
                std::fprintf(stderr, "FloopHole: could not read editor keyboard state (%lu)\n", GetLastError());
                return;
            }
            auto state = previous;
            const auto set = [&](int key, bool pressed) {
                state[key] = (state[key] & 0x7f) | (pressed ? 0x80 : 0);
            };
            const bool shift = (modifiers & Steinberg::kShiftKey) != 0;
            const bool control = (modifiers & Steinberg::kCommandKey) != 0;
            const bool alt = (modifiers & Steinberg::kAlternateKey) != 0;
            set(VK_SHIFT, shift); set(VK_LSHIFT, shift); set(VK_RSHIFT, false);
            set(VK_CONTROL, control); set(VK_LCONTROL, control); set(VK_RCONTROL, false);
            set(VK_MENU, alt); set(VK_LMENU, alt); set(VK_RMENU, false);
            applied = SetKeyboardState(state.data()) != FALSE;
            if (!applied)
                std::fprintf(stderr, "FloopHole: could not set editor keyboard modifiers (%lu)\n", GetLastError());
        }

        ~Modifiers() {
            if (applied && !SetKeyboardState(previous.data()))
                std::fprintf(stderr, "FloopHole: could not restore editor keyboard state (%lu)\n", GetLastError());
        }
    };

    struct Target {
        HWND window = nullptr;
        bool raw = false, system = false;
    };
    std::array<Target, 256> m_targets{};
};

} // namespace flbr
