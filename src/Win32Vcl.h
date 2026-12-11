#pragma once

#include <windows.h>
#include <cstdint>
#include <cstring>
#include <cwchar>

namespace flbr {
namespace vcl {

template<class T>
inline bool read(uintptr_t address, T& value) {
    return address && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                                        &value, sizeof(value), nullptr);
}

inline bool named(uintptr_t address, const char* name) {
    uint8_t length = 0;
    char text[256]{};
    return read(address, length) && length == std::strlen(name) &&
        ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address + 1),
                          text, length, nullptr) && std::memcmp(text, name, length) == 0;
}

// Delphi Win64 VMT and published RTTI layouts, not offsets into a particular plugin build.
inline uintptr_t classVmt(uintptr_t object) {
    uintptr_t vmt = 0, self = 0;
    return read(object, vmt) && vmt >= 200 && read(vmt - 200, self) && self == vmt ? vmt : 0;
}

inline bool classInfo(uintptr_t object, uintptr_t& vmt, uint32_t& size) {
    vmt = classVmt(object);
    return vmt && read(vmt - 128, size) && size >= sizeof(uintptr_t) && size <= 16 * 1024 * 1024;
}

inline uintptr_t parentClass(uintptr_t vmt) {
    uintptr_t parent = 0, result = 0;
    return read(vmt - 120, parent) && read(parent, result) ? result : 0;
}

inline uintptr_t owner(uintptr_t component) {
    uintptr_t value = 0;
    return component && read(component + sizeof(uintptr_t), value) && value != component ? value : 0;
}

inline bool inheritsFrom(uintptr_t object, const char* targetClass) {
    for (uintptr_t vmt = classVmt(object), depth = 0; vmt >= 200 && depth < 64; ++depth, vmt = parentClass(vmt)) {
        uintptr_t namePtr = 0;
        if (read(vmt - 136, namePtr) && namePtr && named(namePtr, targetClass)) return true;
    }
    return false;
}

inline uintptr_t dynamicMethod(uintptr_t object, uint16_t selector) {
    for (uintptr_t vmt = classVmt(object), depth = 0; vmt >= 200 && depth < 64; ++depth, vmt = parentClass(vmt)) {
        uintptr_t table = 0;
        if (!read(vmt - 144, table)) return 0;
        if (!table) continue;
        uint16_t count = 0;
        if (!read(table, count) || count > 4096) return 0;
        const uintptr_t ids = table + sizeof(count);
        const uintptr_t procs = ids + uintptr_t(count) * sizeof(uint16_t);
        for (uint16_t i = 0; i < count; ++i) {
            uint16_t id = 0;
            if (!read(ids + uintptr_t(i) * sizeof(uint16_t), id)) return 0;
            if (id == selector) {
                uintptr_t proc = 0;
                return read(procs + uintptr_t(i) * sizeof(uintptr_t), proc) ? proc : 0;
            }
        }
    }
    return 0;
}

inline uintptr_t publishedField(uintptr_t object, const char* fieldName) {
    uintptr_t vmt = 0;
    uint32_t size = 0;
    if (!classInfo(object, vmt, size)) return 0;
    for (int depth = 0; vmt >= 200 && depth < 64; ++depth, vmt = parentClass(vmt)) {
        uintptr_t table = 0;
        if (!read(vmt - 160, table)) return 0;
        if (!table) continue;
        uint16_t count = 0;
        if (!read(table, count) || count > 4096) return 0;
        uintptr_t entry = table + sizeof(count) + sizeof(uintptr_t);
        for (uint16_t i = 0; i < count; ++i) {
            uint32_t offset = 0;
            uint8_t length = 0;
            if (!read(entry, offset) || !read(entry + 6, length)) return 0;
            if (named(entry + 6, fieldName)) {
                uintptr_t result = 0;
                return offset <= size - sizeof(result) && read(object + offset, result) ? result : 0;
            }
            entry += 7 + length;
        }
    }
    return 0;
}

inline uintptr_t fromHwnd(HWND hwnd) {
    uintptr_t found = 0;
    EnumPropsExW(hwnd, +[](HWND, LPWSTR name, HANDLE value, ULONG_PTR ctx) -> int {
        if (!IS_INTRESOURCE(name) && std::wcsncmp(name, L"ControlOfs", 10) == 0) {
            *reinterpret_cast<uintptr_t*>(ctx) = reinterpret_cast<uintptr_t>(value);
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}

inline uintptr_t popupMenu(uintptr_t control) {
    if (!inheritsFrom(control, "TControl")) return 0;
    const uintptr_t fn = dynamicMethod(control, 0xFFD7 /* TControl.GetPopupMenu */);
    using Fn = uintptr_t(__fastcall*)(void*);
    return fn ? reinterpret_cast<Fn>(fn)(reinterpret_cast<void*>(control)) : 0;
}

} // namespace vcl
} // namespace flbr
