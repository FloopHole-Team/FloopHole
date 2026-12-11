#pragma once

#include "Win32Vcl.h"
#include <cstddef>

namespace flbr {
namespace audioFileDrag {

#pragma pack(push, 1)
struct Property {
    uintptr_t type, getter, setter, stored;
    int32_t index, defaultValue;
    uint16_t nameIndex;
    uint8_t nameLength;
};
#pragma pack(pop)

inline bool saveBeforeDrag(uintptr_t source) {
    // CF_HDROP-only targets cannot request FL Studio's deferred file rendering.
    uintptr_t vmt = 0;
    uint32_t size = 0;
    if (!vcl::classInfo(source, vmt, size)) return false;
    for (int depth = 0; vmt >= 200 && depth < 64; ++depth, vmt = vcl::parentClass(vmt)) {
        uintptr_t type = 0;
        if (!vcl::read(vmt - 168, type)) return false;
        if (!type) continue;
        uint8_t kind = 0, nameLength = 0, unitLength = 0;
        if (!vcl::read(type, kind) || kind != 7 || !vcl::read(type + 1, nameLength)) return false;
        const uintptr_t unit = type + 2 + nameLength + 2 * sizeof(uintptr_t) + sizeof(uint16_t);
        if (!vcl::read(unit, unitLength)) return false;
        uintptr_t entry = unit + 1 + unitLength;
        uint16_t count = 0;
        if (!vcl::read(entry, count) || count > 4096) return false;
        entry += sizeof(count);
        for (uint16_t i = 0; i < count; ++i) {
            Property property{};
            if (!vcl::read(entry, property)) return false;
            if (vcl::named(entry + offsetof(Property, nameLength), "SaveFileBeforeDrag")) {
                uintptr_t propertyType = 0;
                uint8_t propertyKind = 0;
                if (!vcl::read(property.type, propertyType) || !vcl::read(propertyType, propertyKind) ||
                    propertyKind != 3 || !vcl::named(propertyType + 1, "Boolean") ||
                    (property.setter >> 56) != 0xff) return false;
                const uintptr_t offset = property.setter & 0x00ffffffffffffffULL;
                if (offset >= size) return false;
                const uint8_t enabled = 1;
                return WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(source + offset),
                                          &enabled, sizeof(enabled), nullptr) != FALSE;
            }
            entry += sizeof(Property) + property.nameLength;
        }
    }
    return false;
}

inline bool enableWindow(HWND editor) {
    bool enabled = false;
    EnumPropsExW(editor, +[](HWND, LPWSTR name, HANDLE value, ULONG_PTR context) -> int {
        if (IS_INTRESOURCE(name) || std::wcsncmp(name, L"ControlOfs", 10) != 0) return TRUE;
        // The editor HWND can belong to a panel owned by the form with the drag source.
        uintptr_t component = reinterpret_cast<uintptr_t>(value);
        for (int depth = 0; component && depth < 64; ++depth, component = vcl::owner(component)) {
            if (const auto source = vcl::publishedField(component, "DragWAV")) {
                *reinterpret_cast<bool*>(context) = saveBeforeDrag(source);
                return FALSE;
            }
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&enabled));
    return enabled;
}

inline bool enable(HWND editor) {
    if (!editor || !IsWindow(editor)) return false;
    if (enableWindow(editor)) return true;
    bool enabled = false;
    // Edison embeds its audio editor inside a separate wrapper form.
    EnumChildWindows(editor, +[](HWND child, LPARAM context) -> BOOL {
        if (!enableWindow(child)) return TRUE;
        *reinterpret_cast<bool*>(context) = true;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&enabled));
    return enabled;
}

inline bool enableSlicer(HWND editor) {
    if (!editor || !IsWindow(editor)) return false;
    // The legacy Slicer's slice menu and DragWAV share a resource module, not the editor form.
    const auto scope = vcl::publishedField(vcl::fromHwnd(editor), "SliceScope");
    const auto menu = vcl::popupMenu(scope);
    if (!vcl::inheritsFrom(menu, "TMenu")) return false;
    const auto resources = vcl::owner(menu);
    return vcl::inheritsFrom(resources, "TSynthResModule") &&
        saveBeforeDrag(vcl::publishedField(resources, "DragWAV"));
}

} // namespace audioFileDrag
} // namespace flbr
