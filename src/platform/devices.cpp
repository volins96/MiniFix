// SPDX-License-Identifier: GPL-3.0-only
#include "win.h"

#include <objbase.h>

#include <initguid.h>
// clang-format off
#include <cfgmgr32.h>
#include <devpkey.h>
extern "C" {
#include <hidsdi.h>  // some versions of this header lack the extern "C"
}
// clang-format on

#include <cwctype>

#include "devices.h"

namespace mf {

static std::wstring rawName(HANDLE device) {
    UINT n = 0;
    GetRawInputDeviceInfoW(device, RIDI_DEVICENAME, nullptr, &n);
    if (!n || n > 4096) return {};
    std::wstring s(n, 0);
    UINT got = GetRawInputDeviceInfoW(device, RIDI_DEVICENAME, s.data(), &n);
    if (got == static_cast<UINT>(-1)) return {};
    s.resize(wcslen(s.c_str()));
    return s;
}

// "\\?\HID#VID_046D&PID_C08B#7&1a2b#{...}" -> "HID\VID_046D&PID_C08B\7&1a2b"
static std::wstring instanceId(const std::wstring& path) {
    if (path.size() < 5) return {};
    std::wstring s = path.substr(4);
    size_t guid = s.rfind(L"#{");
    if (guid != std::wstring::npos) s.resize(guid);
    for (wchar_t& c : s)
        if (c == L'#') c = L'\\';
    return s;
}

static bool locate(const std::wstring& path, DEVINST& node) {
    std::wstring id = instanceId(path);
    return !id.empty() && CM_Locate_DevNodeW(&node, id.data(), CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS;
}

static std::wstring property(DEVINST node, const DEVPROPKEY& key) {
    wchar_t buf[256] = L"";
    ULONG size = sizeof buf - sizeof(wchar_t);
    DEVPROPTYPE type = 0;
    if (CM_Get_DevNode_PropertyW(node, &key, &type, reinterpret_cast<PBYTE>(buf), &size, 0) != CR_SUCCESS || type != DEVPROP_TYPE_STRING) return {};
    return buf;
}

static std::string idOfPath(const std::wstring& path) {
    DEVINST node;
    GUID container{};
    ULONG size = sizeof container;
    DEVPROPTYPE type = 0;
    // Built-in devices share one "this computer" container; use their path instead.
    static const GUID computer = {0, 0, 0, {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}};
    if (locate(path, node) &&
        CM_Get_DevNode_PropertyW(node, &DEVPKEY_Device_ContainerId, &type, reinterpret_cast<PBYTE>(&container), &size, 0) == CR_SUCCESS &&
        type == DEVPROP_TYPE_GUID && !IsEqualGUID(container, computer) && !IsEqualGUID(container, GUID{})) {
        wchar_t buf[40];
        StringFromGUID2(container, buf, ARRAYSIZE(buf));
        return utf8(buf);
    }
    std::wstring s = path;
    for (wchar_t& c : s) c = static_cast<wchar_t>(towlower(c));
    return utf8(s);
}

static std::string trim(std::wstring s) {
    while (!s.empty() && iswspace(s.back())) s.pop_back();
    size_t i = 0;
    while (i < s.size() && iswspace(s[i])) ++i;
    return utf8(s.substr(i));
}

static std::string nameOfPath(const std::wstring& path) {
    // The product name stored in the device itself, when it has one.
    HANDLE h = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        wchar_t buf[127] = L"";
        bool ok = HidD_GetProductString(h, buf, sizeof buf - sizeof(wchar_t)) != 0;
        CloseHandle(h);
        std::string s = ok ? trim(buf) : "";
        if (!s.empty()) return s;
    }
    DEVINST node;
    if (!locate(path, node)) return {};
    std::wstring s = property(node, DEVPKEY_Device_FriendlyName);
    if (s.empty()) s = property(node, DEVPKEY_Device_DeviceDesc);
    return trim(s);
}

std::string deviceIdOf(HANDLE rawDevice) {
    std::wstring path = rawDevice ? rawName(rawDevice) : std::wstring();
    return path.empty() ? "" : idOfPath(path);
}

std::vector<Device> listDevices() {
    UINT n = 0;
    GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST));
    std::vector<RAWINPUTDEVICELIST> raw(n + 8);
    n = static_cast<UINT>(raw.size());
    UINT got = GetRawInputDeviceList(raw.data(), &n, sizeof(RAWINPUTDEVICELIST));
    std::vector<Device> out;
    if (got == static_cast<UINT>(-1)) return out;
    raw.resize(got);
    for (const RAWINPUTDEVICELIST& r : raw) {
        if (r.dwType != RIM_TYPEMOUSE && r.dwType != RIM_TYPEKEYBOARD) continue;
        std::wstring path = rawName(r.hDevice);
        if (path.empty() || path.find(L"ROOT#RDP") != std::wstring::npos) continue;
        std::string id = idOfPath(path), name = nameOfPath(path);
        Device* d = nullptr;
        for (Device& x : out)
            if (x.id == id) d = &x;
        if (!d) {
            out.push_back({id, name});
            d = &out.back();
        }
        if (d->name.empty()) d->name = name;
        (r.dwType == RIM_TYPEMOUSE ? d->mouse : d->keyboard) = true;
    }
    return out;
}

}  // namespace mf
