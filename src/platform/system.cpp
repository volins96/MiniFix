// SPDX-License-Identifier: GPL-3.0-only
#include "system.h"

#include <shlobj.h>
#include <winhttp.h>

#include <thread>

#include "../core/json.h"
#include "../version.h"

namespace mf {

static std::wstring exePath() {
    std::wstring s(32768, 0);
    s.resize(GetModuleFileNameW(nullptr, s.data(), static_cast<DWORD>(s.size())));
    return s;
}

std::wstring dataFolder() {
    wchar_t test[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"MINIFIX_DATA", test, MAX_PATH);
    if (n > 0 && n < MAX_PATH) return test;
    std::wstring folder = exePath();
    folder.resize(folder.find_last_of(L'\\'));
    if (GetFileAttributesW((folder + L"\\portable.txt").c_str()) != INVALID_FILE_ATTRIBUTES) return folder;
    PWSTR roaming = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming))) folder = std::wstring(roaming) + L"\\MiniFix";
    CoTaskMemFree(roaming);
    CreateDirectoryW(folder.c_str(), nullptr);
    return folder;
}

bool readFile(const std::wstring& path, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart < 16 * 1024 * 1024;
    if (ok) {
        out.resize(static_cast<size_t>(size.QuadPart));
        DWORD got = 0;
        ok = ReadFile(f, out.data(), static_cast<DWORD>(out.size()), &got, nullptr) && got == out.size();
    }
    CloseHandle(f);
    return ok;
}

bool writeFile(const std::wstring& path, const std::string& text) {
    std::wstring temp = path + L".new";
    HANDLE f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD done = 0;
    bool ok = WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &done, nullptr) && done == text.size() && FlushFileBuffers(f);
    CloseHandle(f);
    ok = ok && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileW(temp.c_str());
    return ok;
}

void keepAwake(bool on) { SetThreadExecutionState(on ? ES_CONTINUOUS | ES_SYSTEM_REQUIRED : ES_CONTINUOUS); }

static const wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

static std::wstring runCommand() { return L"\"" + exePath() + L"\" --tray"; }

bool startsWithWindows() {
    wchar_t buf[2048];
    DWORD size = sizeof buf;
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, L"MiniFix", RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) return false;
    return lstrcmpiW(buf, runCommand().c_str()) == 0;
}

bool setStartWithWindows(bool on) {
    if (!on) {
        LSTATUS r = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, L"MiniFix");
        return r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND;
    }
    std::wstring cmd = runCommand();
    return RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, L"MiniFix", REG_SZ, cmd.c_str(), static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

static std::string latestVersion() {
    std::string body;
    HINTERNET session = WinHttpOpen(L"MiniFix/" MINIFIX_VERSION, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
    if (!session) return {};
    WinHttpSetTimeouts(session, 10000, 10000, 10000, 10000);
    HINTERNET connection = WinHttpConnect(session, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", L"/repos/" MINIFIX_REPO "/releases/latest", nullptr, WINHTTP_NO_REFERER,
                                                        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                                   : nullptr;
    if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(request, nullptr)) {
        DWORD status = 0, size = sizeof status;
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
        char buf[8192];
        DWORD got = 0;
        while (status == 200 && body.size() < 4 * 1024 * 1024 && WinHttpReadData(request, buf, sizeof buf, &got) && got) body.append(buf, got);
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);

    Json j;
    if (body.empty() || !Json::parse(body, j)) return {};
    std::string tag = j["tag_name"].asString(), version;
    for (char c : tag)
        if ((c >= '0' && c <= '9') || c == '.') version += c;
    return version.size() < 20 ? version : "";
}

void checkForUpdate(std::function<void(std::string)> found) {
    std::thread([found = std::move(found)] {
        std::string v = latestVersion();
        if (!v.empty()) found(v);
    }).detach();
}

}  // namespace mf
