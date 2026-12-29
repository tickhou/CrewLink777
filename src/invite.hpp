#pragma once
#include "link.hpp"

namespace crew {
inline constexpr char invitePrefix[] = "CL777-16 ";
inline string invitation(const string &ip, const string &code) {
    address(ip);
    check(validCode(code), "Bad invite");
    return invitePrefix + ip + " " + code;
}
inline std::pair<string, string> parseInvite(string text) {
    check(text.size() < 66, "Invalid invite");
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' '))
        text.pop_back();
    constexpr auto start = sizeof(invitePrefix) - 1;
    auto split = text.find(' ', start);
    check(text.rfind(invitePrefix, 0) == 0 && split != string::npos && text.find('\0') == string::npos,
          "Copy a CrewLink 777 invitation first");
    auto ip = text.substr(start, split - start), code = text.substr(split + 1);
    check(invitation(ip, code) == text, "Bad invite");
    return {ip, code};
}
#if defined(_WIN32) && !defined(CREW_MOCK_CLIPBOARD)
inline bool copyInvitation(const string &text) {
    auto data = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
    if (!data)
        return false;
    auto raw = static_cast<wchar_t *>(GlobalLock(data));
    if (!raw) {
        GlobalFree(data);
        return false;
    }
    std::copy(text.begin(), text.end(), raw);
    raw[text.size()] = 0;
    GlobalUnlock(data);
    bool copied = false;
    HWND owner = GetActiveWindow();
    if (owner && OpenClipboard(owner)) {
        if (EmptyClipboard()) {
            UINT format = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
            HGLOBAL marker = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(DWORD));
            if (marker && (!format || !SetClipboardData(format, marker)))
                GlobalFree(marker);
            copied = SetClipboardData(CF_UNICODETEXT, data) != nullptr;
        }
        CloseClipboard();
    }
    if (!copied)
        GlobalFree(data);
    return copied;
}
inline string pasteInvitation() {
    char out[67]{};
    if (!OpenClipboard(nullptr))
        return {};
    auto data = GetClipboardData(CF_UNICODETEXT);
    if (data) {
        auto ptr = static_cast<const wchar_t *>(GlobalLock(data));
        if (ptr) {
            auto n = std::min<size_t>(66, GlobalSize(data) / sizeof(wchar_t));
            for (size_t i = 0; i < n && ptr[i]; i++)
                out[i] = ptr[i] < 128 ? char(ptr[i]) : '?';
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return out;
}
#else
bool copyInvitation(const string &text);
string pasteInvitation();
#endif
} // namespace crew
