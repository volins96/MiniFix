// SPDX-License-Identifier: GPL-3.0-only
#include "clipboard.h"

#include <cstring>

namespace mf {
namespace {

constexpr size_t kMostBytes = 64u << 20;

// Opens the clipboard for a moment, with a window of its own: Windows wants one for writing.
class Open {
public:
    Open() : window_(CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr)) {
        for (int i = 0; i < 20 && !(open_ = OpenClipboard(window_)); ++i) Sleep(5);
    }
    ~Open() {
        if (open_) CloseClipboard();
        DestroyWindow(window_);
    }
    explicit operator bool() const { return open_; }

private:
    HWND window_;
    BOOL open_ = FALSE;
};

// These are not plain memory. Windows makes the usual ones again from the others.
bool isHandle(UINT f) {
    return f == CF_BITMAP || f == CF_METAFILEPICT || f == CF_PALETTE || f == CF_ENHMETAFILE || f == CF_OWNERDISPLAY ||
           (f >= CF_DSPTEXT && f <= CF_DSPENHMETAFILE) || (f >= CF_PRIVATEFIRST && f <= CF_GDIOBJLAST);
}

}  // namespace

bool ClipboardLoan::remember() {
    if (kept_ && !changed()) return true;
    Open open;
    if (!open) return false;
    items_.clear();
    kept_ = false;
    size_t bytes = 0;
    for (UINT f = EnumClipboardFormats(0); f; f = EnumClipboardFormats(f)) {
        if (isHandle(f)) continue;
        HANDLE h = GetClipboardData(f);
        const size_t n = h ? GlobalSize(h) : 0;
        const void* p = n ? GlobalLock(h) : nullptr;
        if (!p) continue;
        bytes += n;
        if (bytes <= kMostBytes) items_.push_back({f, std::vector<char>(static_cast<const char*>(p), static_cast<const char*>(p) + n)});
        GlobalUnlock(h);
        if (bytes > kMostBytes) return false;
    }
    number_ = GetClipboardSequenceNumber();
    return kept_ = true;
}

bool ClipboardLoan::text(std::string& out) {
    Open open;
    HANDLE h = open ? GetClipboardData(CF_UNICODETEXT) : nullptr;
    const wchar_t* p = h ? static_cast<const wchar_t*>(GlobalLock(h)) : nullptr;
    if (!p) return false;
    const size_t most = GlobalSize(h) / sizeof(wchar_t);
    size_t n = 0;
    while (n < most && n < 512 && p[n]) ++n;
    out = utf8(std::wstring(p, n));
    GlobalUnlock(h);
    return true;
}

void ClipboardLoan::giveBack() {
    if (!kept_ || !changed()) return;
    {
        Open open;
        if (!open) return;
        EmptyClipboard();
        auto put = [](UINT format, const void* data, size_t n) {
            HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, n);
            if (!mem) return;
            if (void* p = GlobalLock(mem)) {
                std::memcpy(p, data, n);
                GlobalUnlock(mem);
                if (SetClipboardData(format, mem)) return;
            }
            GlobalFree(mem);
        };
        for (const Item& i : items_) put(i.format, i.data.data(), i.data.size());
        // It is not new, so the clipboard history does not need it a second time.
        const DWORD no = 0;
        put(RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing"), &no, sizeof no);
    }
    number_ = GetClipboardSequenceNumber();
}

}  // namespace mf
