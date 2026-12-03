// setup.cpp — CS OpenClient 1.6 installer.
// Windows x64 only, no external dependencies.
#include <windows.h>
#include <windowsx.h>
#include <shlobj.h>
#include <objbase.h>
#include <shellapi.h>
#include <commdlg.h>
#include <filesystem>
#include <string>
#include <vector>
#include <thread>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <cstdint>

namespace fs = std::filesystem;
using std::wstring;
using std::vector;

// ---------- theme ----------
const COLORREF CLR_HEADER   = RGB(38, 46, 34);   // header band, slightly darker
static COLORREF g_clrHeader = CLR_HEADER;        // matched to the logo bitmap at runtime
const COLORREF CLR_BG       = RGB(56, 68, 48);   // VGUI olive
const COLORREF CLR_PANEL    = RGB(44, 54, 38);   // inset panels / inputs
const COLORREF CLR_BORDER   = RGB(104, 122, 86);
const COLORREF CLR_TEXT     = RGB(240, 240, 218);
const COLORREF CLR_SUBTEXT  = RGB(172, 186, 152);
const COLORREF CLR_ACCENT   = RGB(212, 158, 52); // CS 1.6 orange, primary action
const COLORREF CLR_ACCENT_T = RGB(40, 30, 10);   // text on the accent button
const COLORREF CLR_BTN      = RGB(74, 92, 60);
const COLORREF CLR_BTN_PRS  = RGB(60, 76, 48);
const COLORREF CLR_PROG     = RGB(166, 184, 118);
const COLORREF CLR_PROG_HI  = RGB(198, 212, 152);

// client geometry at 96 DPI
const int BASE_W = 580;
const int BASE_H = 456;

struct Layout {
    RECT header, accent, logo, title, subtitle, label, edit, browse, hint;
    RECT radio1, radio2, chk1, note, bar, pct, status, detail, footer, btnPrimary, btnCancel;
};

static Layout L;
static int   g_dpi = 96;
static inline int S(int v) { return MulDiv(v, g_dpi, 96); }

// ---------- state ----------
HWND g_hEdit, g_hBrowse, g_hInstall, g_hCancel, g_hRadio1, g_hRadio2, g_hChk1;
HWND g_uiWnd = nullptr;   // the window that shows progress right now
bool g_preferPortable = false;
bool g_optShortcuts = true;    // ownerdraw buttons keep no state, so we do
bool g_optPortable = false;
HINSTANCE g_hInst;
HBITMAP g_hLogo = nullptr;
HFONT g_fTitle, g_fHead, g_fBody, g_fSmall, g_fBtn, g_fPct;
HBRUSH g_brBg, g_brHeader, g_brPanel;
volatile bool g_running = false, g_done = false, g_abort = false;
volatile long g_progress = 0;   // 0..1000
CRITICAL_SECTION g_statusCS;
wstring g_status = L"Готово к установке.";
wstring g_detail;
wstring g_dest;
uintmax_t g_needBytes = 0;
size_t g_fileCount = 0;

// repaints are throttled: without this the window is redrawn thousands of times
// during an install, which looks like flickering and half-painted text
static ULONGLONG g_lastRepaint = 0;

static bool ShouldRepaint(bool force = false) {
    const ULONGLONG now = GetTickCount64();
    if (!force && now - g_lastRepaint < 40) return false;
    g_lastRepaint = now;
    return true;
}

static void SetStatus(const wchar_t* s, bool force = false) {
    EnterCriticalSection(&g_statusCS);
    g_status = s;
    LeaveCriticalSection(&g_statusCS);
    if (g_uiWnd && ShouldRepaint(force)) InvalidateRect(g_uiWnd, nullptr, FALSE);
}
static void SetDetail(const wstring& s) {
    EnterCriticalSection(&g_statusCS);
    g_detail = s;
    LeaveCriticalSection(&g_statusCS);
    if (g_uiWnd && ShouldRepaint()) InvalidateRect(g_uiWnd, nullptr, FALSE);
}
static void SetProgress(int permille) {
    InterlockedExchange(&g_progress, permille);
    if (g_uiWnd && ShouldRepaint(permille >= 1000)) InvalidateRect(g_uiWnd, nullptr, FALSE);
}

// ---------- small helpers ----------
static wstring ExeDir() {
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return fs::path(buf).parent_path().wstring();
}

static bool DirExists(const wstring& p) {
    std::error_code ec;
    return fs::is_directory(p, ec);
}

static void MakeDirs(const wstring& p) {
    std::error_code ec;
    fs::create_directories(p, ec);
}

static wstring FormatBytes(uintmax_t bytes) {
    wchar_t buf[64];
    if (bytes >= (1ull << 30)) {
        const unsigned whole = (unsigned)(bytes >> 30);
        const unsigned frac = (unsigned)(((bytes & ((1ull << 30) - 1)) * 10) / (1ull << 30));
        wsprintfW(buf, L"%u,%u ГБ", whole, frac);
    } else if (bytes >= (1ull << 20)) {
        wsprintfW(buf, L"%u МБ", (unsigned)(bytes >> 20));
    } else {
        wsprintfW(buf, L"%u КБ", (unsigned)(bytes >> 10));
    }
    return buf;
}

static wstring EtaText(unsigned long long done, unsigned long long total, ULONGLONG startTick) {
    if (done == 0 || total <= done) return wstring();
    const ULONGLONG elapsedMs = GetTickCount64() - startTick;
    if (elapsedMs < 1500) return wstring();
    const unsigned long long speed = done * 1000ull / elapsedMs;      // bytes per second
    if (speed == 0) return wstring();
    const unsigned long long left = (total - done) / speed;
    wchar_t buf[160];
    if (left >= 60)
        wsprintfW(buf, L"осталось ~%u мин %u с  •  %s/с", (unsigned)(left / 60), (unsigned)(left % 60),
                  FormatBytes(speed).c_str());
    else
        wsprintfW(buf, L"осталось ~%u с  •  %s/с", (unsigned)left, FormatBytes(speed).c_str());
    return buf;
}

static HFONT MakeFont(int px, int weight, const wchar_t* face) {
    return CreateFontW(-S(px), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_SWISS, face);
}

static void DrawTextIn(HDC dc, HFONT f, COLORREF color, const RECT& r, const wchar_t* t, UINT flags) {
    HFONT old = (HFONT)SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    RECT rc = r;
    DrawTextW(dc, t, -1, &rc, flags);
    SelectObject(dc, old);
}

static void CreateThemeResources() {
    if (g_fBody) return;
    g_fTitle = MakeFont(18, FW_BOLD, L"Tahoma");
    g_fHead  = MakeFont(15, FW_BOLD, L"Tahoma");
    g_fBody  = MakeFont(12, FW_NORMAL, L"Tahoma");
    g_fSmall = MakeFont(11, FW_NORMAL, L"Tahoma");
    g_fBtn   = MakeFont(12, FW_BOLD, L"Tahoma");
    g_fPct   = MakeFont(12, FW_BOLD, L"Tahoma");
    g_brBg     = CreateSolidBrush(CLR_BG);
    g_brHeader = CreateSolidBrush(g_clrHeader);
    g_brPanel  = CreateSolidBrush(CLR_PANEL);
    g_hLogo = (HBITMAP)LoadImageW(g_hInst, MAKEINTRESOURCE(2), IMAGE_BITMAP, 0, 0, LR_DEFAULTCOLOR);
    if (g_hLogo) {
        // sample the logo's own background so the header band is seamless
        BITMAP bm{};
        if (GetObjectW(g_hLogo, sizeof(bm), &bm) && bm.bmWidth > 0) {
            BITMAPINFO bi{};
            bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bi.bmiHeader.biWidth = 1;
            bi.bmiHeader.biHeight = -1;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            DWORD pixel = 0;
            HDC dc = GetDC(nullptr);
            if (dc) {
                if (GetDIBits(dc, g_hLogo, 0, 1, &pixel, &bi, DIB_RGB_COLORS) == 1)
                    g_clrHeader = RGB(pixel & 0xFF, (pixel >> 8) & 0xFF, (pixel >> 16) & 0xFF);
                ReleaseDC(nullptr, dc);
            }
        }
    }
}

static bool CreateShortcut(const wstring& linkPath, const wstring& target, const wstring& args,
                           const wstring& workDir, const wstring& icon = wstring()) {
    CoInitialize(nullptr);
    IShellLinkW* pShellLink = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&pShellLink);
    if (FAILED(hr)) return false;
    pShellLink->SetPath(target.c_str());
    pShellLink->SetArguments(args.c_str());
    pShellLink->SetWorkingDirectory(workDir.c_str());
    pShellLink->SetDescription(L"CS OpenClient 1.6 (build 10210)");
    if (!icon.empty()) pShellLink->SetIconLocation(icon.c_str(), 0);
    IPersistFile* pPersist = nullptr;
    hr = pShellLink->QueryInterface(IID_IPersistFile, (void**)&pPersist);
    bool ok = false;
    if (SUCCEEDED(hr)) {
        ok = SUCCEEDED(pPersist->Save(linkPath.c_str(), TRUE));
        pPersist->Release();
    }
    pShellLink->Release();
    CoUninitialize();
    return ok;
}

// ---------- uninstall ----------
static const wchar_t kProductName[] = L"CS OpenClient 1.6";
static const wchar_t kDefaultDir[] = L"C:\\Program Files\\CS 1.6 OpenClient";

static const wchar_t kSetupKey[] = L"Software\\CS16OpenClient";
static const wchar_t kUninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\CS16OpenClient_10210";
// ---------- install path helpers ----------
static wchar_t PathSep() { return fs::path::preferred_separator; }
static wstring SepStr() { return wstring(1, PathSep()); }

static bool FileExistsW(const wstring& p) {
    std::error_code ec;
    return fs::is_regular_file(p, ec);
}

static bool DirHasEntries(const wstring& p) {
    std::error_code ec;
    fs::directory_iterator it(p, ec);
    return !ec && it != fs::directory_iterator();
}

// "D:" / "D:\" -> "D:\CS 1.6 OpenClient"; a non-empty folder that is not a game folder
// also gets the product folder appended, so the game is never unpacked into a drive root
static wstring NormalizeTarget(wstring p) {
    while (!p.empty() && (p.back() == L' ' || p.back() == L'"' || (int)p.back() == 9)) p.pop_back();
    while (!p.empty() && (p.front() == L' ' || p.front() == L'"' || (int)p.front() == 9)) p.erase(p.begin());
    const wchar_t sep = PathSep();
    while (p.size() > 3 && (p.back() == sep || p.back() == L'/')) p.pop_back();
    if (p.empty()) return kDefaultDir;
    // a drive-relative path such as "C:Games" is turned into the absolute "C:\Games"
    if (p.size() > 2 && p[1] == L':' && p[2] != sep && p[2] != L'/') p.insert(2, SepStr());
    const bool driveColon = (p.size() == 2 && p[1] == L':');
    const bool driveRoot  = (p.size() == 3 && p[1] == L':' && (p[2] == sep || p[2] == L'/'));
    if (driveColon || driveRoot) return p.substr(0, 2) + SepStr() + kProductName;
    if (DirExists(p) && DirHasEntries(p) && !FileExistsW(p + SepStr() + L"hl.exe"))
        return p + SepStr() + kProductName;
    return p;
}


// ---------- single-file payload (game data appended to setup.exe) ----------
// layout: "CS16PAY1" | uint32 count | entries{uint16 nameBytes, UTF-16 name, uint64 size} | data
// trailer at end of file: uint64 payloadStart | "CS16OCP1"
struct PayloadEntry { wstring name; unsigned long long size, offset; };
static vector<PayloadEntry> g_payload;
static unsigned long long   g_payloadStart = 0;
static bool                 g_embedded = false;

static bool ReadPayloadIndex() {
    g_payload.clear();
    g_payloadStart = 0;
    g_embedded = false;
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    FILE* f = _wfopen(self, L"rb");
    if (!f) return false;
    bool ok = false;
    if (_fseeki64(f, 0, SEEK_END) == 0) {
        const long long size = _ftelli64(f);
        if (size > 64 && _fseeki64(f, size - 16, SEEK_SET) == 0) {
            unsigned long long start = 0;
            char magic[8] = {0};
            if (fread(&start, 8, 1, f) == 1 && fread(magic, 1, 8, f) == 8 &&
                memcmp(magic, "CS16OCP1", 8) == 0 && start < (unsigned long long)size) {
                if (_fseeki64(f, (long long)start, SEEK_SET) == 0) {
                    char hdr[8] = {0};
                    unsigned int count = 0;
                    if (fread(hdr, 1, 8, f) == 8 && memcmp(hdr, "CS16PAY1", 8) == 0 &&
                        fread(&count, 4, 1, f) == 1 && count > 0 && count < 100000) {
                        ok = true;
                        for (unsigned int i = 0; i < count; ++i) {
                            unsigned short nb = 0;
                            unsigned long long sz = 0;
                            if (fread(&nb, 2, 1, f) != 1 || nb < 2 || nb > 4000) { ok = false; break; }
                            wstring name(nb / 2, L' ');
                            if (fread(&name[0], 1, nb, f) != nb) { ok = false; break; }
                            if (fread(&sz, 8, 1, f) != 1) { ok = false; break; }
                            PayloadEntry e;
                            e.name = name;
                            e.size = sz;
                            e.offset = 0;
                            g_payload.push_back(e);
                        }
                        if (ok) {
                            unsigned long long acc = (unsigned long long)_ftelli64(f);
                            g_payloadStart = acc;
                            for (auto& e : g_payload) { e.offset = acc; acc += e.size; }
                        }
                    }
                }
            }
        }
    }
    fclose(f);
    if (!ok) g_payload.clear();
    g_embedded = ok;
    return ok;
}

// the uninstaller is this very exe without the appended payload (a few hundred KB)
static bool WriteUninstaller(const wstring& dest) {
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    FILE* in = _wfopen(self, L"rb");
    if (!in) return false;
    unsigned long long limit = 0;
    if (_fseeki64(in, 0, SEEK_END) == 0) {
        limit = (unsigned long long)_ftelli64(in);
        if (g_embedded && g_payloadStart > 0 && g_payloadStart < limit) limit = g_payloadStart;
        if (_fseeki64(in, 0, SEEK_SET) != 0) { fclose(in); return false; }
    }
    const fs::path outPath = fs::path(dest) / L"uninstall.exe";
    FILE* out = _wfopen(outPath.c_str(), L"wb");
    if (!out) { fclose(in); return false; }
    vector<char> buf(1u << 20);
    unsigned long long left = limit;
    bool ok = true;
    while (left > 0) {
        const size_t chunk = (size_t)(left < (unsigned long long)buf.size() ? left : buf.size());
        const size_t rd = fread(buf.data(), 1, chunk, in);
        if (rd == 0) { ok = false; break; }
        if (fwrite(buf.data(), 1, rd, out) != rd) { ok = false; break; }
        left -= rd;
    }
    fclose(out);
    fclose(in);
    return ok;
}

static bool ExtractPayload(HWND dlg, const wstring& dest) {
    (void)dlg;
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    FILE* f = _wfopen(self, L"rb");
    if (!f) return false;
    vector<char> buf(1u << 20);
    unsigned long long total = 0, done = 0;
    for (const auto& e : g_payload) total += e.size;
    if (total == 0) total = 1;
    bool ok = true;
    size_t n = 0;
    int lastPermille = -1;
    const ULONGLONG startTick = GetTickCount64();
    for (const auto& e : g_payload) {
        if (g_abort) { ok = false; break; }
        if (_fseeki64(f, (long long)e.offset, SEEK_SET) != 0) { ok = false; break; }
        // Payload names come from the exe trailer: never allow escaping dest.
        const fs::path relative(e.name);
        if (relative.is_absolute() || relative.has_root_name() || relative.has_root_directory()) {
            ok = false; break;
        }
        bool escapes = false;
        for (const fs::path& part : relative) {
            if (part == L"..") { escapes = true; break; }
        }
        if (escapes) { ok = false; break; }
        const fs::path out = fs::path(dest) / relative;
        MakeDirs(out.parent_path().wstring());
        FILE* w = _wfopen(out.c_str(), L"wb");
        if (!w) { ok = false; break; }
        unsigned long long left = e.size;
        while (left > 0) {
            const size_t chunk = (size_t)(left < (unsigned long long)buf.size() ? left : buf.size());
            const size_t rd = fread(buf.data(), 1, chunk, f);
            if (rd == 0) { ok = false; break; }
            if (fwrite(buf.data(), 1, rd, w) != rd) { ok = false; break; }
            left -= rd;
            done += rd;
            const int permille = (int)(done * 1000 / total);
            if (permille != lastPermille) {
                lastPermille = permille;
                SetProgress(permille);
                wstring st = L"Распаковка файлов…";
                const wstring eta = EtaText(done, total, startTick);
                if (!eta.empty()) st += L"  " + eta;
                SetStatus(st.c_str());
            }
            if (g_abort) { ok = false; break; }
        }
        fclose(w);
        if (!ok) break;
        ++n;
        wchar_t line[160];
        wsprintfW(line, L"Файл %u из %u: %s", (unsigned)n, (unsigned)g_payload.size(),
                  out.filename().c_str());
        SetDetail(line);
    }
    fclose(f);
    return ok;
}

// entries written by earlier builds of this installer; cleaned on install/uninstall
static const wchar_t kLegacySetupKey[] = L"Software\\V3tR1l1oN\\CS16Setup";
static const wchar_t kLegacyUninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\CS16_10210";

static wstring ReadInstallDirFromRegistry() {
    for (const wchar_t* path : { kSetupKey, kLegacySetupKey }) {
        wchar_t def[MAX_PATH]{};
        DWORD len = MAX_PATH * sizeof(wchar_t);
        HKEY key;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_READ, &key) == ERROR_SUCCESS) {
            RegQueryValueExW(key, L"InstallDir", nullptr, nullptr, (BYTE*)def, &len);
            RegCloseKey(key);
            if (def[0]) return wstring(def);
        }
    }
    return wstring();
}

static void WriteUninstallRegistry(const wstring& dest) {
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, nullptr,
                        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
        auto SetStr = [&](const wchar_t* name, const wstring& val) {
            RegSetValueExW(key, name, 0, REG_SZ, (const BYTE*)val.c_str(), (DWORD)((val.size() + 1) * sizeof(wchar_t)));
        };
        SetStr(L"DisplayName", kProductName);
        SetStr(L"DisplayVersion", L"1.1.2.7 / 10210");
        SetStr(L"UninstallString", L"\"" + dest + L"\\uninstall.exe\"");
        SetStr(L"QuietUninstallString", L"\"" + dest + L"\\uninstall.exe\" -silent");
        SetStr(L"DisplayIcon", FileExistsW(dest + SepStr() + L"cstrike" + SepStr() + L"cstrike.ico")
                                ? dest + SepStr() + L"cstrike" + SepStr() + L"cstrike.ico"
                                : dest + SepStr() + L"uninstall.exe");
        SetStr(L"InstallLocation", dest);
        SetStr(L"Publisher", L"V3tR1l1oN");
        DWORD one = 1;
        RegSetValueExW(key, L"NoModify", 0, REG_DWORD, (const BYTE*)&one, sizeof(one));
        RegSetValueExW(key, L"NoRepair", 0, REG_DWORD, (const BYTE*)&one, sizeof(one));
        RegCloseKey(key);
    }
}

// Remembers the last install path so the next launch offers it by default.
static void WriteSetupKey(const wstring& dest) {
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSetupKey, 0, nullptr,
                        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(key, L"InstallDir", 0, REG_SZ,
                       (const BYTE*)dest.c_str(), (DWORD)((dest.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(key);
    }
}

static void RemoveLegacyEntries() {
    RegDeleteKeyW(HKEY_CURRENT_USER, kLegacyUninstallKey);
    RegDeleteKeyW(HKEY_CURRENT_USER, kLegacySetupKey);
}

// ---------- uninstaller ----------
struct UninstallReport {
    unsigned files = 0, dirs = 0, links = 0, keys = 0, failed = 0;
    unsigned long long bytes = 0;
    vector<wstring> linkNames, keyNames;
    wstring note;
};

static void RemoveUninstallRegistry(UninstallReport& rep) {
    struct KeyRef { HKEY root; const wchar_t* path; };
    const KeyRef keys[] = {
        { HKEY_CURRENT_USER, kUninstallKey },
        { HKEY_CURRENT_USER, kSetupKey },
        { HKEY_CURRENT_USER, kLegacyUninstallKey },
        { HKEY_CURRENT_USER, kLegacySetupKey },
    };
    for (const auto& k : keys) {
        HKEY h = nullptr;
        if (RegOpenKeyExW(k.root, k.path, 0, KEY_READ, &h) != ERROR_SUCCESS) continue;
        RegCloseKey(h);
        if (RegDeleteKeyW(k.root, k.path) == ERROR_SUCCESS) {
            ++rep.keys;
            rep.keyNames.push_back(wstring(L"HKCU" + wstring(1, PathSep())) + k.path);
        }
    }
}

static bool StartsWithNoCase(const wstring& text, const wstring& prefix) {
    if (text.size() < prefix.size()) return false;
    return _wcsnicmp(text.c_str(), prefix.c_str(), prefix.size()) == 0;
}

static bool SafeToRemoveTree(const wstring& path) {
    wstring t = path;
    while (!t.empty() && (t.back() == L'\\' || t.back() == L'/')) t.pop_back();
    if (t.size() < 4) return false;                     // "", "C:", "C:\"
    if (t.size() == 2 && t[1] == L':') return false;    // drive root
    std::error_code ec;
    if (!fs::exists(t, ec)) return false;
    // A stale registry key must never turn into "delete this arbitrary folder".
    if (!FileExistsW(t + SepStr() + L"hl.exe") &&
        !FileExistsW(t + SepStr() + L"version_build10210.txt"))
        return false;
    return true;
}

static wstring ShortcutTarget(const wstring& linkPath) {
    wstring result;
    CoInitialize(nullptr);
    IShellLinkW* link = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_IShellLinkW, (void**)&link))) {
        IPersistFile* file = nullptr;
        if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, (void**)&file))) {
            if (SUCCEEDED(file->Load(linkPath.c_str(), STGM_READ))) {
                wchar_t buf[MAX_PATH]{};
                if (SUCCEEDED(link->GetPath(buf, MAX_PATH, nullptr, 0))) result = buf;
            }
            file->Release();
        }
        link->Release();
    }
    CoUninitialize();
    return result;
}

// Removes our shortcuts; shortcuts of other installations stay untouched.
static void RemoveShortcutsFor(const wstring& dir, UninstallReport& rep) {
    std::error_code ec;
    wchar_t desktop[MAX_PATH]{};
    SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desktop);
    wchar_t programs[MAX_PATH]{};
    SHGetFolderPathW(nullptr, CSIDL_PROGRAMS, nullptr, 0, programs);

    const wchar_t* names[] = { L"CS OpenClient 1.6.lnk", L"CS 1.6 OpenClient.lnk", L"Counter-Strike 1.6.lnk" };
    for (const wchar_t* name : names) {
        const wstring lnk = wstring(desktop) + L"\\" + name;
        if (!fs::exists(lnk, ec)) continue;
        const wstring target = ShortcutTarget(lnk);
        if (target.empty() || !StartsWithNoCase(target, dir)) continue;
        if (fs::remove(lnk, ec) && !ec) {
            ++rep.links;
            rep.linkNames.push_back(wstring(L"Рабочий стол: ") + name);
        }
    }

    for (const wchar_t* name : {kProductName, L"CS 1.6 OpenClient"}) {
        const wstring smDir = wstring(programs) + SepStr() + name;
        if (!fs::is_directory(smDir, ec)) continue;
        const wstring links[] = { wstring(name) + L".lnk", wstring(L"Удалить ") + name + L".lnk" };
        for (const auto& link : links) {
            const wstring lnk = smDir + SepStr() + link;
            if (!StartsWithNoCase(ShortcutTarget(lnk), dir)) continue;
            if (fs::remove(lnk, ec) && !ec) {
                ++rep.links;
                rep.linkNames.push_back(wstring(L"Меню «Пуск»: ") + link);
            }
        }
        if (fs::is_empty(smDir, ec) && !ec) fs::remove(smDir, ec);
    }

    const wstring legacy = wstring(programs) + L"\\Counter-Strike 1.6";
    if (fs::is_directory(legacy, ec)) {
        const wstring gameLnk = legacy + L"\\Counter-Strike 1.6.lnk";
        if (StartsWithNoCase(ShortcutTarget(gameLnk), dir)) {
            fs::remove(gameLnk, ec);
            ++rep.links;
            if (fs::is_empty(legacy, ec) && !ec) fs::remove(legacy, ec);
        }
    }
}

static bool IsElevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION el{};
    DWORD cb = sizeof(el);
    const bool elevated =
        GetTokenInformation(token, TokenElevation, &el, cb, &cb) && el.TokenIsElevated != 0;
    CloseHandle(token);
    return elevated;
}

static bool WriteOemFile(const wstring& path, const wstring& text) {
    const int need = WideCharToMultiByte(CP_OEMCP, 0, text.c_str(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    if (need <= 0) return false;
    vector<char> buf((size_t)need);
    WideCharToMultiByte(CP_OEMCP, 0, text.c_str(), (int)text.size(), buf.data(), need, nullptr, nullptr);
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return false;
    const bool ok = fwrite(buf.data(), 1, buf.size(), f) == buf.size();
    fclose(f);
    return ok;
}

// cmd.exe reads .bat files in the OEM code page: embed 8.3 short paths so that
// non-ANSI folder names survive the WideCharToMultiByte conversion.
static wstring ShortPathForBatch(const wstring& path) {
    wchar_t buf[MAX_PATH]{};
    const DWORD result = GetShortPathNameW(path.c_str(), buf, MAX_PATH);
    if (result > 0 && result < MAX_PATH) return buf;
    return path;
}

// A running exe cannot delete itself and keeps its folder locked while it lives, so the
// folder and the uninstaller are removed by a detached helper that waits for us to exit.
static bool ScheduleSelfRemoval(const wstring& dir, const wstring& selfPath) {
    const wstring batDir = ShortPathForBatch(dir);
    const wstring batSelf = ShortPathForBatch(selfPath);
    wchar_t tempDir[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, tempDir)) return false;
    wchar_t name[64];
    wsprintfW(name, L"cs16oc_rem_%u.bat", (unsigned)GetCurrentProcessId());
    const wstring bat = wstring(tempDir) + name;

    wstring text;
    text += L"@echo off\r\n";
    text += L"setlocal\r\n";
    text += L"for /l %%i in (1,1,150) do (\r\n";
    text += L"  if not exist \"" + batSelf + L"\" goto gone\r\n";
    text += L"  del /f /q \"" + batSelf + L"\" >nul 2>nul\r\n";
    text += L"  ping -n 2 127.0.0.1 >nul\r\n";
    text += L")\r\n";
    text += L":gone\r\n";
    text += L"for /l %%i in (1,1,60) do (\r\n";
    text += L"  if not exist \"" + batDir + L"\" goto done\r\n";
    text += L"  rmdir /s /q \"" + batDir + L"\" >nul 2>nul\r\n";
    text += L"  ping -n 2 127.0.0.1 >nul\r\n";
    text += L")\r\n";
    text += L":done\r\n";
    text += L"del /f /q \"%~f0\" >nul 2>nul\r\n";
    text += L"endlocal\r\n";

    if (!WriteOemFile(bat, text)) return false;

    const wstring cmdLine = L"cmd.exe /c \"" + bat + L"\"";
    vector<wchar_t> cl(cmdLine.begin(), cmdLine.end());
    cl.push_back(0);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    // CREATE_NO_WINDOW alone: DETACHED_PROCESS cannot be combined with it, and the helper
    // must survive our exit, which a console-less cmd does fine
    const BOOL ok = CreateProcessW(nullptr, cl.data(), nullptr, nullptr, FALSE,
                                   CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    return ok != FALSE;
}

static void ShowUninstallWindow(const wstring& dest);   // defined next to the painter

// Deletes shortcuts, the app-list entry, every file of the game and finally the folder.
static void UninstallWork(const wstring& dest, UninstallReport& rep, bool ui) {
    // Validate first: a stale registry key must not remove unrelated shortcuts.
    if (!SafeToRemoveTree(dest)) return;

    if (ui) SetStatus(L"Удаление ярлыков...");
    RemoveShortcutsFor(dest, rep);

    if (ui) SetStatus(L"Удаление записи в списке программ...");
    RemoveUninstallRegistry(rep);


    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const wstring selfPath = self;

    if (ui) SetStatus(L"Удаление файлов игры...");

    std::error_code ec;
    vector<fs::path> files, dirs;
    vector<uintmax_t> sizes;
    for (fs::recursive_directory_iterator it(dest, fs::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec)) {
        if (ec) { ec.clear(); continue; }
        std::error_code e2;
        if (it->is_directory(e2)) {
            dirs.push_back(it->path());
        } else if (it->is_regular_file(e2)) {
            if (_wcsicmp(it->path().c_str(), selfPath.c_str()) == 0) continue;
            files.push_back(it->path());
            sizes.push_back(it->file_size(e2));
        }
    }

    unsigned long long total = 0, done = 0;
    for (auto s : sizes) total += s;
    if (total == 0) total = 1;
    int lastPermille = -1;

    for (size_t i = 0; i < files.size(); ++i) {
        if (g_abort) break;
        std::error_code rm;
        if (fs::remove(files[i], rm) && !rm) {
            ++rep.files;
            rep.bytes += (unsigned long long)sizes[i];
        } else {
            ++rep.failed;
        }
        done += sizes[i];
        if (ui) {
            const int permille = (int)(done * 1000 / total);
            if (permille != lastPermille) {
                lastPermille = permille;
                SetProgress(permille);
                wchar_t line[160];
                wsprintfW(line, L"Удалено %u из %u файлов", (unsigned)rep.files, (unsigned)files.size());
                SetDetail(line);
            }
        }
    }

    // folders, deepest first
    std::sort(dirs.begin(), dirs.end(), [](const fs::path& a, const fs::path& b) {
        return a.native().size() > b.native().size();
    });
    for (auto& d : dirs) {
        std::error_code rm;
        if (fs::remove(d, rm) && !rm) ++rep.dirs;
    }

    if (ui) {
        SetStatus(L"Удаление папки игры...");
        SetDetail(L"");
    }

    if (!ScheduleSelfRemoval(dest, selfPath)) {
        const wstring cmd = L"/c ping -n 3 127.0.0.1 >nul & del /f /q \"" + selfPath +
                            L"\" & rmdir /s /q \"" + dest + L"\" >nul 2>nul";
        ShellExecuteW(nullptr, L"open", L"cmd.exe", cmd.c_str(), nullptr, SW_HIDE);
    }

    // Program Files and other protected folders need administrator rights
    if (DirHasEntries(dest) && !IsElevated() && !wcsstr(GetCommandLineW(), L"-elevated")) {
        wchar_t self2[MAX_PATH]{};
        GetModuleFileNameW(nullptr, self2, MAX_PATH);
        // Pass the target explicitly: after our deletions the registry key and
        // possibly the exe's folder may be gone in the elevated child.
        const wstring args = L"-uninstall -silent -elevated -dest \"" + dest + L"\"";
        vector<wchar_t> argBuf(args.begin(), args.end());
        argBuf.push_back(0);
        HINSTANCE elevated = ShellExecuteW(nullptr, L"runas", self2, argBuf.data(), nullptr, SW_HIDE);
        rep.note = reinterpret_cast<INT_PTR>(elevated) > 32
            ? L"Нужны права администратора — запрошено повышение прав."
            : L"Не удалось запросить права администратора — удаление не завершено.";
    }
}

// Runs from the game folder (uninstall.exe) or as setup.exe -uninstall.
static void RunUninstall(bool silent) {
    std::error_code ec;
    wstring dest = ExeDir();
    if (!fs::exists(fs::path(dest) / L"hl.exe", ec)) {
        const wstring fromRegistry = ReadInstallDirFromRegistry();
        if (!fromRegistry.empty()) dest = fromRegistry;
    }
    int argc = 0;
    if (wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        for (int i = 1; i + 1 < argc; ++i) {
            if (_wcsicmp(argv[i], L"-dest") == 0) { dest = argv[i + 1]; break; }
        }
        LocalFree(argv);
    }
    while (!dest.empty() && (dest.back() == L'\\' || dest.back() == L'/')) dest.pop_back();
    if (dest.empty()) return;

    if (!silent) {
        ShowUninstallWindow(dest);
        return;
    }

    UninstallReport rep;
    UninstallWork(dest, rep, false);
}

// ---------- source scan ----------
static void ScanSource() {
    g_needBytes = 0;
    g_fileCount = 0;
    if (g_embedded) {
        for (const auto& e : g_payload) {
            ++g_fileCount;
            g_needBytes += (uintmax_t)e.size;
        }
        return;
    }
    std::error_code ec;
    fs::path src = fs::path(ExeDir()) / L"game_data";
    for (fs::recursive_directory_iterator it(src, fs::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec)) {
        if (ec) { ec.clear(); continue; }
        if (it->is_regular_file(ec)) {
            ++g_fileCount;
            g_needBytes += it->file_size(ec);
        }
    }
}

// ---------- installer thread ----------
static void InstallThread(HWND dlg) {
    wchar_t pathBuf[MAX_PATH]{};
    GetWindowTextW(g_hEdit, pathBuf, MAX_PATH);
    g_dest = NormalizeTarget(pathBuf);
    SetWindowTextW(g_hEdit, g_dest.c_str());
    const wstring src = ExeDir() + SepStr() + L"game_data";

    const bool portable      = g_optPortable;
    const bool wantShortcuts = g_optShortcuts;
    const bool embedded      = g_embedded;

    if (!embedded && !DirExists(src)) {
        MessageBoxW(dlg, L"Не найдена папка game_data рядом с setup.exe.\nУстановка прервана.",
                    L"Ошибка", MB_ICONERROR);
        goto fail;
    }
    if (g_dest.empty()) {
        MessageBoxW(dlg, L"Укажите папку установки.", L"Ошибка", MB_ICONERROR);
        goto fail;
    }
    {
        wchar_t winDir[MAX_PATH]{};
        GetWindowsDirectoryW(winDir, MAX_PATH);
        if (StartsWithNoCase(g_dest, winDir)) {
            MessageBoxW(dlg, L"Нельзя устанавливать игру в папку Windows.\nВыберите другую папку.",
                        kProductName, MB_ICONERROR);
            goto fail;
        }
    }

    const bool destExisted = DirExists(g_dest);

    SetStatus(L"Подготовка файлов...");
    {
        vector<fs::path> files;
        uintmax_t total = 0;
        std::error_code ec;
        if (embedded) {
            for (const auto& e : g_payload) total += (uintmax_t)e.size;
        } else {
            for (fs::recursive_directory_iterator it(src, ec), end; it != end; it.increment(ec)) {
                if (ec) { ec.clear(); continue; }
                if (it->is_regular_file(ec)) {
                    files.push_back(it->path());
                    total += it->file_size(ec);
                }
            }
        }
        if (total == 0) total = 1;

        // free space check: required size + 128 MB margin
        std::error_code ecSpace;
        fs::path volume = fs::absolute(g_dest, ecSpace).root_path();
        fs::space_info si = fs::space(volume, ecSpace);
        if (!ecSpace && si.available < total + (128ull << 20)) {
            MessageBoxW(dlg, L"Недостаточно места на выбранном диске.", L"Ошибка", MB_ICONERROR);
            goto fail;
        }

        MakeDirs(g_dest);

        if (embedded) {
            SetStatus(L"Распаковка файлов...");
            if (!ExtractPayload(dlg, g_dest)) {
                if (!g_abort) {
                    SetStatus(L"Не удалось распаковать файлы игры.");
                    MessageBoxW(dlg, L"Не удалось распаковать файлы игры.\n"
                                     L"Проверьте свободное место и права на запись.",
                                L"Ошибка", MB_ICONERROR);
                }
                goto fail;
            }
        } else {
            SetStatus(L"Копирование файлов...");
            uintmax_t done = 0;
            int copyErrors = 0;
            int lastPct = -1;
            const size_t count = files.size();
            const ULONGLONG startTick = GetTickCount64();
            for (size_t i = 0; i < count; ++i) {
                if (g_abort) break;
                const fs::path& f = files[i];
                fs::path rel = fs::relative(f, src);
                fs::path out = fs::path(g_dest) / rel;
                MakeDirs(out.parent_path().wstring());
                fs::copy_file(f, out, fs::copy_options::overwrite_existing, ec);
                if (ec) { ++copyErrors; ec.clear(); continue; }
                done += fs::file_size(f, ec);
                int pct = (int)(done * 1000 / total);
                if (pct != lastPct) {
                    lastPct = pct;
                    wchar_t buf[128];
                    wsprintfW(buf, L"Файл %u из %u: %s", (unsigned)(i + 1), (unsigned)count,
                              out.filename().c_str());
                    SetDetail(buf);
                    SetProgress(pct);
                    wstring st = L"Копирование файлов…";
                    const wstring eta = EtaText(done, total, startTick);
                    if (!eta.empty()) st += L"  " + eta;
                    SetStatus(st.c_str());
                }
            }
            if (copyErrors > 0) {
                wchar_t errText[160];
                wsprintfW(errText, L"Установка завершена с ошибками: %d файл(ов) не скопировано.", copyErrors);
                SetStatus(errText);
                MessageBoxW(dlg, errText, L"Предупреждение", MB_ICONWARNING);
            }
        }

        if (g_abort) {
            if (!destExisted) {
                // the folder was created by this run: leave nothing behind
                std::error_code rm;
                fs::remove_all(g_dest, rm);
                SetStatus(L"Установка отменена — созданная папка удалена.");
            } else {
                SetStatus(L"Установка отменена — файлы в папке могут быть неполными.");
            }
            SetDetail(L"");
            g_running = false;
            return;
        }
    }

    // the uninstaller lives in the game folder and is registered in the system, so the
    // game can be removed both from its folder and from the Windows app list
    {
        if (!WriteUninstaller(g_dest)) {
            SetStatus(L"Ошибка: не удалось создать деинсталлятор — установка не завершена.");
            goto fail;
        }
        WriteUninstallRegistry(g_dest);
        if (!portable) WriteSetupKey(g_dest);
        {
            HKEY key = nullptr;
            if (RegCreateKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                                KEY_WRITE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
                const DWORD flag = portable ? 1u : 0u;
                RegSetValueExW(key, L"Portable", 0, REG_DWORD, (const BYTE*)&flag, sizeof(flag));
                RegCloseKey(key);
            }
        }
        RemoveLegacyEntries();
    }

    // shortcuts
    if (wantShortcuts) {
        SetStatus(L"Создание ярлыков...");
        wchar_t desktop[MAX_PATH]{};
        SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desktop);
        const wstring exe = g_dest + SepStr() + L"hl.exe";
        // the real Counter-Strike icon from the game data, not the Half-Life one
        const wstring csIcon = g_dest + SepStr() + L"cstrike" + SepStr() + L"cstrike.ico";
        const wstring icon = FileExistsW(csIcon) ? csIcon : wstring();
        const wstring shortcutName = wstring(kProductName) + L".lnk";
        const wstring desktopLnk = wstring(desktop) + SepStr() + shortcutName;
        CreateShortcut(desktopLnk, exe, L"-game cstrike", g_dest, icon);

        wchar_t programs[MAX_PATH]{};
        SHGetFolderPathW(nullptr, CSIDL_PROGRAMS, nullptr, 0, programs);
        const wstring smDir = wstring(programs) + SepStr() + kProductName;
        MakeDirs(smDir);
        CreateShortcut(smDir + SepStr() + shortcutName, exe, L"-game cstrike", g_dest, icon);
        CreateShortcut(smDir + SepStr() + L"Удалить " + shortcutName,
                       g_dest + SepStr() + L"uninstall.exe", L"", g_dest, icon);
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | SHCNF_FLUSHNOWAIT, nullptr, nullptr);
    }

    // marker file with build info
    {
        wstring marker = g_dest + L"\\version_build10210.txt";
        FILE* fp = _wfopen(marker.c_str(), L"w");
        if (fp) {
            fputs("CS OpenClient 1.6 - source reconstruction (build 10210)\n"
                  "Exe version 1.1.2.7 (cstrike)\n"
                  "Exe build: 19:06:31 Oct  7 2024 (10210)\n"
                  "License: GNU GPL v3  |  game content: Valve Corporation\n", fp);
            fclose(fp);
        }
    }

    SetProgress(1000);
    SetStatus(L"Установка завершена — игра готова к запуску.");
    wchar_t doneText[160];
    wsprintfW(doneText, L"Установлено файлов: %u • %s", (unsigned)g_fileCount,
              FormatBytes(g_needBytes).c_str());
    SetDetail(doneText);
    g_done = true;
    EnableWindow(g_hInstall, TRUE);
    EnableWindow(g_hBrowse, TRUE);
    InvalidateRect(g_hBrowse, nullptr, TRUE);
    EnableWindow(g_hEdit, FALSE);
    EnableWindow(g_hRadio1, FALSE);
    EnableWindow(g_hRadio2, FALSE);
    EnableWindow(g_hChk1, FALSE);
    SetWindowTextW(g_hCancel, L"Закрыть");
    SetFocus(g_hInstall);
    InvalidateRect(dlg, nullptr, TRUE);
    g_running = false;
    return;

fail:
    SetStatus(L"Установка не выполнена.");
    SetDetail(L"");
    g_running = false;
    EnableWindow(g_hInstall, TRUE);
    EnableWindow(g_hBrowse, TRUE);
    EnableWindow(g_hEdit, TRUE);
    InvalidateRect(dlg, nullptr, TRUE);
}

// ---------- painting ----------
static wstring g_hintText;

static const wchar_t* PrimaryText() { return g_done ? L"Запустить игру" : L"Установить"; }

static void DrawButton(HDC dc, const RECT& c, const wchar_t* text, bool primary,
                       bool pressed, bool disabled, bool focus) {
    COLORREF fill = primary ? CLR_ACCENT : (pressed ? CLR_BTN_PRS : CLR_BTN);
    COLORREF textColor = primary ? CLR_ACCENT_T : CLR_TEXT;
    if (disabled) {
        fill = CLR_PANEL;
        textColor = RGB(120, 132, 106);
    }
    if (primary && pressed && !disabled) fill = RGB(190, 138, 40);

    HPEN pen = CreatePen(PS_SOLID, 1, disabled ? CLR_BORDER : (primary ? RGB(232, 182, 76) : CLR_BORDER));
    HBRUSH br = CreateSolidBrush(fill);
    HPEN oldPen = (HPEN)SelectObject(dc, pen);
    HBRUSH oldBr = (HBRUSH)SelectObject(dc, br);
    RoundRect(dc, c.left, c.top, c.right, c.bottom, S(6), S(6));
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBr);
    DeleteObject(pen);
    DeleteObject(br);

    DrawTextIn(dc, g_fBtn, textColor, c, text, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (focus) {
        RECT f = c;
        InflateRect(&f, -S(4), -S(4));
        DrawFocusRect(dc, &f);
    }
}

// every paint goes to an off-screen bitmap and is blitted in one go (no flicker)
struct BufferPaint {
    HWND      w = nullptr;
    PAINTSTRUCT ps{};
    HDC       win = nullptr, mem = nullptr;
    HBITMAP   bmp = nullptr, old = nullptr;
    RECT      rc{};

    void Begin(HWND wnd) {
        w = wnd;
        win = BeginPaint(w, &ps);
        GetClientRect(w, &rc);
        mem = CreateCompatibleDC(win);
        bmp = CreateCompatibleBitmap(win, rc.right ? rc.right : 1, rc.bottom ? rc.bottom : 1);
        old = (HBITMAP)SelectObject(mem, bmp);
    }
    void End() {
        BitBlt(win, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(w, &ps);
    }
};

// radios and the checkbox are drawn here: the native ones use the system palette and
// look foreign on the dark Counter-Strike background
static void DrawSelector(HDC dc, const RECT& rc, bool checked, bool radio,
                         const wchar_t* text, bool enabled) {
    HBRUSH bg = CreateSolidBrush(CLR_BG);
    FillRect(dc, &rc, bg);

    const int box = S(15);
    const int top = rc.top + ((rc.bottom - rc.top) - box) / 2;
    RECT g{ rc.left + S(1), top, rc.left + S(1) + box, top + box };

    const COLORREF ring = enabled ? (checked ? CLR_ACCENT : CLR_BORDER) : RGB(96, 104, 88);
    HPEN pen = CreatePen(PS_SOLID, S(1) + 1, ring);
    HPEN  oldPen = (HPEN)SelectObject(dc, pen);
    HBRUSH oldBr = (HBRUSH)SelectObject(dc, GetStockObject(NULL_BRUSH));

    if (radio) {
        Ellipse(dc, g.left, g.top, g.right, g.bottom);
        if (checked) {
            HBRUSH dot = CreateSolidBrush(enabled ? CLR_ACCENT : RGB(96, 104, 88));
            HBRUSH od = (HBRUSH)SelectObject(dc, dot);
            RECT d = g;
            InflateRect(&d, -S(4), -S(4));
            Ellipse(dc, d.left, d.top, d.right, d.bottom);
            SelectObject(dc, od);
            DeleteObject(dot);
        }
    } else if (checked) {
        HBRUSH fill = CreateSolidBrush(enabled ? CLR_ACCENT : RGB(96, 104, 88));
        HBRUSH of = (HBRUSH)SelectObject(dc, fill);
        RoundRect(dc, g.left, g.top, g.right, g.bottom, S(4), S(4));
        SelectObject(dc, of);
        DeleteObject(fill);

        HPEN tick = CreatePen(PS_SOLID, S(2), CLR_ACCENT_T);
        HPEN ot = (HPEN)SelectObject(dc, tick);
        MoveToEx(dc, g.left + S(3), g.top + S(8), nullptr);
        LineTo(dc, g.left + S(6), g.top + S(11));
        LineTo(dc, g.right - S(3), g.top + S(4));
        SelectObject(dc, ot);
        DeleteObject(tick);
    } else {
        RoundRect(dc, g.left, g.top, g.right, g.bottom, S(4), S(4));
    }

    SelectObject(dc, oldBr);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
    DeleteObject(bg);

    RECT tr{ g.right + S(8), rc.top, rc.right, rc.bottom };
    DrawTextIn(dc, g_fBody, enabled ? CLR_TEXT : RGB(138, 146, 126), tr, text,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void PaintDialog(HWND dlg) {
    BufferPaint bp;
    bp.Begin(dlg);
    HDC hdc = bp.mem;

    RECT rc;
    GetClientRect(dlg, &rc);
    FillRect(hdc, &rc, g_brBg);

    // header band + accent line
    FillRect(hdc, &L.header, g_brHeader);
    HBRUSH accent = CreateSolidBrush(CLR_ACCENT);
    FillRect(hdc, &L.accent, accent);
    DeleteObject(accent);

    // logo
    if (g_hLogo) {
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP oldBmp = (HBITMAP)SelectObject(mem, g_hLogo);
        RECT lr = L.logo;
        BitBlt(hdc, lr.left, lr.top, lr.right - lr.left, lr.bottom - lr.top, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldBmp);
        DeleteDC(mem);
    }

    DrawTextIn(hdc, g_fTitle, CLR_TEXT, L.title, L"УСТАНОВКА CS OPENCLIENT 1.6",
               DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    DrawTextIn(hdc, g_fSmall, CLR_SUBTEXT, L.subtitle,
               L"Сборка из исходников • x64 • build 10210",
               DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    DrawTextIn(hdc, g_fBody, CLR_TEXT, L.label, L"Папка установки:", DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextIn(hdc, g_fSmall, CLR_SUBTEXT, L.hint, g_hintText.c_str(), DT_LEFT | DT_TOP | DT_WORDBREAK);
    DrawTextIn(hdc, g_fSmall, RGB(150, 164, 132), L.note,
               L"Ярлыки создаются только по галочке — независимо от режима установки.\n"
               L"Деинсталлятор в папке игры удаляет всё без следов и показывает отчёт.",
               DT_LEFT | DT_TOP | DT_WORDBREAK);

    // path field frame (the edit inside has no border, so its text sits vertically centred)
    {
        HBRUSH panel = CreateSolidBrush(CLR_PANEL);
        FillRect(hdc, &L.edit, panel);
        DeleteObject(panel);
        HPEN border = CreatePen(PS_SOLID, 1, CLR_BORDER);
        HPEN oldPen = (HPEN)SelectObject(hdc, border);
        HBRUSH oldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, L.edit.left, L.edit.top, L.edit.right + 1, L.edit.bottom + 1);
        SelectObject(hdc, oldBr);
        SelectObject(hdc, oldPen);
        DeleteObject(border);
    }

    // progress bar
    {
        HBRUSH panel = CreateSolidBrush(CLR_PANEL);
        FillRect(hdc, &L.bar, panel);
        DeleteObject(panel);

        int p = (int)InterlockedExchangeAdd(&g_progress, 0);
        if (p > S(2)) {
            RECT f = L.bar;
            InflateRect(&f, -S(2), -S(2));
            f.right = f.left + (long)((f.right - f.left) * p / 1000);
            HBRUSH fill = CreateSolidBrush(CLR_PROG);
            FillRect(hdc, &f, fill);
            DeleteObject(fill);
            RECT hi = f;
            hi.bottom = hi.top + S(2);
            HBRUSH hiBr = CreateSolidBrush(CLR_PROG_HI);
            FillRect(hdc, &hi, hiBr);
            DeleteObject(hiBr);
        }

        HPEN border = CreatePen(PS_SOLID, 1, CLR_BORDER);
        HPEN oldPen = (HPEN)SelectObject(hdc, border);
        HBRUSH oldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, L.bar.left, L.bar.top, L.bar.right + 1, L.bar.bottom + 1);
        SelectObject(hdc, oldBr);
        SelectObject(hdc, oldPen);
        DeleteObject(border);

        wchar_t pct[16];
        wsprintfW(pct, L"%d%%", p / 10);
        DrawTextIn(hdc, g_fPct, CLR_TEXT, L.pct, pct, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }

    wstring statusCopy, detailCopy;
    EnterCriticalSection(&g_statusCS);
    statusCopy = g_status;
    detailCopy = g_detail;
    LeaveCriticalSection(&g_statusCS);

    DrawTextIn(hdc, g_fBody, CLR_TEXT, L.status, statusCopy.c_str(),
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (!detailCopy.empty())
        DrawTextIn(hdc, g_fSmall, CLR_SUBTEXT, L.detail, detailCopy.c_str(),
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    DrawTextIn(hdc, g_fSmall, RGB(126, 142, 110), L.footer, L"build 10210 · V3tR1l1oN",
               DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // buttons are owner-drawn children; redraw them on top of the background
    auto paintChild = [&](HWND h, const wchar_t* t, bool primary) {
        if (!IsWindowVisible(h)) return;
        RECT wr;
        GetWindowRect(h, &wr);
        POINT pt{ wr.left, wr.top };
        ScreenToClient(dlg, &pt);
        RECT c{ pt.x, pt.y, pt.x + (wr.right - wr.left), pt.y + (wr.bottom - wr.top) };
        const bool disabled = !IsWindowEnabled(h);
        const bool pressed = (GetKeyState(VK_LBUTTON) & 0x8000) && GetFocus() == h;
        DrawButton(hdc, c, t, primary, pressed, disabled, GetFocus() == h);
    };
    paintChild(g_hBrowse, g_done ? L"Открыть папку" : L"Обзор", false);
    paintChild(g_hInstall, PrimaryText(), !g_done);
    paintChild(g_hCancel, g_done ? L"Закрыть" : L"Отмена", false);

    bp.End();
}

// ---------- layout ----------
static void ComputeLayout() {
    const int W = S(BASE_W), M = S(24), R = W - M;

    L.header   = { 0, 0, W, S(104) };
    L.accent   = { 0, S(102), W, S(104) };
    L.logo     = { (W - S(512)) / 2, S(16), (W - S(512)) / 2 + S(512), S(48) };
    L.title    = { M, S(54), R, S(78) };
    L.subtitle = { M, S(78), R, S(96) };

    L.label  = { M, S(114), S(300), S(134) };
    const int browseW = S(130);
    L.browse = { R - browseW, S(140), R, S(172) };
    L.edit   = { M, S(140), R - browseW - S(8), S(172) };
    L.hint   = { M, S(178), R, S(216) };

    L.radio1 = { M, S(222), M + S(186), S(244) };
    L.radio2 = { M + S(190), S(222), R, S(244) };
    L.chk1   = { M + S(23), S(248), R, S(270) };
    L.note   = { M + S(46), S(276), R, S(320) };

    const int pctW = S(56);
    L.bar = { M, S(330), R - pctW - S(10), S(350) };
    L.pct = { R - pctW, S(330), R, S(350) };

    L.status = { M, S(360), R, S(380) };
    L.detail = { M, S(380), R, S(398) };

    L.btnCancel  = { R - S(116), S(404), R, S(440) };
    L.btnPrimary = { R - S(116) - S(10) - S(172), S(404), R - S(116) - S(10), S(440) };
    L.footer     = { M, S(404), R - S(116) - S(10) - S(172) - S(12), S(440) };
}

static void UpdateHint() {
    wchar_t path[MAX_PATH]{};
    GetWindowTextW(g_hEdit, path, MAX_PATH);
    const wstring raw = path;
    const wstring target = NormalizeTarget(raw);

    std::error_code ec;
    const fs::path volume = fs::absolute(target, ec).root_path();
    fs::space_info si = fs::space(volume, ec);

    wchar_t buf[512];
    if (!ec && !volume.empty()) {
        wsprintfW(buf, L"Свободно %s  •  требуется %s",
                  FormatBytes(si.available).c_str(), FormatBytes(g_needBytes).c_str());
    } else {
        wsprintfW(buf, L"Требуется %s", FormatBytes(g_needBytes).c_str());
    }
    g_hintText = wstring(buf) + L"\n" + L"Игра будет установлена в: " + target;
    InvalidateRect(GetParent(g_hEdit), &L.hint, FALSE);
}

// ---------- themed folder picker (compact, Windows-like) ----------
static const wchar_t kPickClass[] = L"CS16PickClass";

struct PickItem { wstring label; wstring path; bool special; };
struct PickState {
    HWND win = nullptr, list = nullptr, up = nullptr, ok = nullptr, cancel = nullptr;
    RECT header{}, accent{}, title{}, pathBox{}, listBox{}, hint{};
    RECT btnUp{}, btnOk{}, btnCancel{};
    wstring cur;                 // empty means "Этот компьютер"
    wstring chosen;              // captured while the list still exists
    vector<PickItem> items;
    bool done = false, accepted = false;
};
static PickState PK;

static wstring KnownFolder(int csidl) {
    wchar_t buf[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, csidl, nullptr, 0, buf))) return buf;
    return wstring();
}

static void PickLayout() {
    PK.header    = { 0, 0, S(460), S(56) };
    PK.accent    = { 0, S(54), S(460), S(56) };
    PK.title     = { S(16), S(8), S(444), S(40) };
    PK.pathBox   = { S(16), S(64), S(444), S(92) };
    PK.listBox   = { S(16), S(98), S(444), S(272) };
    PK.hint      = { S(16), S(276), S(444), S(294) };
    PK.btnUp     = { S(16), S(300), S(96), S(332) };
    PK.btnOk     = { S(292), S(300), S(368), S(332) };
    PK.btnCancel = { S(376), S(300), S(444), S(332) };
}

static void PickFill() {
    if (!PK.list) return;
    SendMessageW(PK.list, LB_RESETCONTENT, 0, 0);
    PK.items.clear();

    auto add = [&](const wstring& label, const wstring& path, bool special) {
        if (path.empty() && !special) return;
        PickItem it;
        it.label = label;
        it.path = path;
        it.special = special;
        const int idx = (int)SendMessageW(PK.list, LB_ADDSTRING, 0, (LPARAM)label.c_str());
        SendMessageW(PK.list, LB_SETITEMDATA, idx, (LPARAM)PK.items.size());
        PK.items.push_back(it);
    };

    const wchar_t sep = PathSep();
    const bool atRoot = PK.cur.empty();
    const bool driveRoot = !atRoot && (PK.cur.size() <= 3);

    // shortcuts first: desktop, documents, and the "this computer" root
    add(L"Рабочий стол", KnownFolder(CSIDL_DESKTOPDIRECTORY), true);
    add(L"Документы", KnownFolder(CSIDL_PERSONAL), true);
    {
        wchar_t profile[MAX_PATH]{};
        if (GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH)) {
            const wstring downloads = wstring(profile) + SepStr() + L"Downloads";
            if (DirExists(downloads)) add(L"Загрузки", downloads, true);
        }
    }
    if (!atRoot) {
        add(L"Этот компьютер", wstring(), true);
        if (!driveRoot)
            add(L"..   на уровень выше", fs::path(PK.cur).parent_path().wstring(), true);
    }

    if (atRoot || driveRoot) {
        const DWORD mask = GetLogicalDrives();
        for (int i = 0; i < 26; ++i) {
            if (!(mask & (1u << i))) continue;
            wstring root(1, (wchar_t)(L'A' + i));
            root += L':';
            root += sep;
            const UINT type = GetDriveTypeW(root.c_str());
            if (type == DRIVE_NO_ROOT_DIR) continue;
            const wchar_t* kind = L"Диск";
            if (type == DRIVE_FIXED) kind = L"Локальный диск";
            else if (type == DRIVE_REMOVABLE) kind = L"Съёмный диск";
            else if (type == DRIVE_REMOTE) kind = L"Сетевой диск";
            else if (type == DRIVE_CDROM) kind = L"CD/DVD";
            else if (type == DRIVE_RAMDISK) kind = L"RAM-диск";
            wstring label = wstring(kind) + L"  (" + wstring(1, (wchar_t)(L'A' + i)) + L":)";
            add(label, root, false);
        }
    } else {
        vector<wstring> names;
        std::error_code ec;
        for (fs::directory_iterator it(fs::path(PK.cur), fs::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec)) {
            if (ec) { ec.clear(); continue; }
            std::error_code e2;
            if (it->is_directory(e2)) names.push_back(it->path().filename().wstring());
        }
        std::sort(names.begin(), names.end());
        for (const auto& n : names) add(n, (fs::path(PK.cur) / n).wstring(), false);
    }

    SendMessageW(PK.list, LB_SETCURSEL, (WPARAM)-1, 0);
    if (PK.win) InvalidateRect(PK.win, nullptr, FALSE);
}

static void PickEnter(const wstring& path) {
    PK.cur = path;
    PickFill();
}

static void PickOpenSelected() {
    const int sel = (int)SendMessageW(PK.list, LB_GETCURSEL, 0, 0);
    if (sel < 0) return;
    const int idx = (int)SendMessageW(PK.list, LB_GETITEMDATA, sel, 0);
    if (idx < 0 || (size_t)idx >= PK.items.size()) return;
    const PickItem& it = PK.items[(size_t)idx];
    if (!it.special && it.path.empty()) { PickEnter(wstring()); return; }   // "Этот компьютер"
    PickEnter(it.path);
}

static void PickUp() {
    if (PK.cur.empty()) return;
    const wstring parent = fs::path(PK.cur).parent_path().wstring();
    PickEnter(parent);   // a drive root's parent is empty -> "Этот компьютер"
}

// what the OK button returns
static wstring PickChosen() {
    const int sel = (int)SendMessageW(PK.list, LB_GETCURSEL, 0, 0);
    if (sel >= 0) {
        const int idx = (int)SendMessageW(PK.list, LB_GETITEMDATA, sel, 0);
        if (idx >= 0 && (size_t)idx < PK.items.size()) {
            const PickItem& it = PK.items[(size_t)idx];
            if (!it.path.empty()) return it.path;      // folder under the cursor wins
        }
    }
    return PK.cur;
}

static void PickPaint(HWND win) {
    BufferPaint bp;
    bp.Begin(win);
    HDC hdc = bp.mem;
    RECT rc;
    GetClientRect(win, &rc);
    FillRect(hdc, &rc, g_brBg);
    FillRect(hdc, &PK.header, g_brHeader);
    HBRUSH accent = CreateSolidBrush(CLR_ACCENT);
    FillRect(hdc, &PK.accent, accent);
    DeleteObject(accent);

    DrawTextIn(hdc, g_fHead, CLR_TEXT, PK.title, L"Выберите папку для игры",
               DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    HBRUSH panel = CreateSolidBrush(CLR_PANEL);
    FillRect(hdc, &PK.pathBox, panel);
    DeleteObject(panel);
    HPEN border = CreatePen(PS_SOLID, 1, CLR_BORDER);
    HPEN oldPen = (HPEN)SelectObject(hdc, border);
    HBRUSH oldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, PK.pathBox.left, PK.pathBox.top, PK.pathBox.right + 1, PK.pathBox.bottom + 1);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(border);

    RECT pr = PK.pathBox;
    pr.left += S(10);
    pr.right -= S(10);
    const wstring shown = PK.cur.empty() ? wstring(L"Этот компьютер") : PK.cur;
    DrawTextIn(hdc, g_fBody, CLR_TEXT, pr, shown.c_str(),
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);

    DrawTextIn(hdc, g_fSmall, CLR_SUBTEXT, PK.hint,
               L"Выберите папку и нажмите «ОК» — окно закроется.",
               DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    auto paintBtn = [&](HWND h, const wchar_t* t, bool primary) {
        RECT wr;
        GetWindowRect(h, &wr);
        POINT pt{ wr.left, wr.top };
        ScreenToClient(win, &pt);
        RECT c{ pt.x, pt.y, pt.x + (wr.right - wr.left), pt.y + (wr.bottom - wr.top) };
        DrawButton(hdc, c, t, primary, false, !IsWindowEnabled(h), false);
    };
    paintBtn(PK.up, L"Вверх", false);
    paintBtn(PK.ok, L"ОК", true);
    paintBtn(PK.cancel, L"Отмена", false);

    bp.End();
}

static LRESULT CALLBACK PickProc(HWND win, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        PickLayout();
        PK.win = win;
        PK.list = CreateWindowExW(0, L"LISTBOX", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
            PK.listBox.left, PK.listBox.top, PK.listBox.right - PK.listBox.left,
            PK.listBox.bottom - PK.listBox.top, win, (HMENU)201, g_hInst, nullptr);
        SendMessageW(PK.list, WM_SETFONT, (WPARAM)g_fBody, TRUE);
        auto mkBtn = [&](int id, const RECT& r, const wchar_t* t) {
            return CreateWindowExW(0, L"BUTTON", t,
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                r.left, r.top, r.right - r.left, r.bottom - r.top,
                win, (HMENU)(INT_PTR)id, g_hInst, nullptr);
        };
        PK.up     = mkBtn(202, PK.btnUp, L"Вверх");
        PK.ok     = mkBtn(203, PK.btnOk, L"ОК");
        PK.cancel = mkBtn(204, PK.btnCancel, L"Отмена");
        for (HWND h : { PK.up, PK.ok, PK.cancel })
            SendMessageW(h, WM_SETFONT, (WPARAM)g_fBtn, TRUE);
        PickFill();
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        PickPaint(win);
        return 0;
    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wp;
        SetBkColor(dc, CLR_PANEL);
        SetTextColor(dc, CLR_TEXT);
        return (LRESULT)g_brPanel;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* di = (DRAWITEMSTRUCT*)lp;
        if (di->CtlType != ODT_BUTTON || !di->hwndItem) break;
        const wchar_t* txt = L"";
        bool primary = false;
        if (di->hwndItem == PK.up) txt = L"Вверх";
        else if (di->hwndItem == PK.ok) { txt = L"ОК"; primary = true; }
        else if (di->hwndItem == PK.cancel) txt = L"Отмена";
        else break;
        DrawButton(di->hDC, di->rcItem, txt, primary,
                   (di->itemState & ODS_SELECTED) != 0,
                   (di->itemState & ODS_DISABLED) != 0,
                   (di->itemState & ODS_FOCUS) != 0);
        return TRUE;
    }
    case WM_COMMAND: {
        const int id = LOWORD(wp);
        const int code = HIWORD(wp);
        if (id == 201 && code == LBN_DBLCLK) { PickOpenSelected(); return 0; }
        if (id == 202 && code == BN_CLICKED) { PickUp(); return 0; }
        if (id == 203 && code == BN_CLICKED) { PK.accepted = true; PK.done = true; return 0; }
        if (id == 204 && code == BN_CLICKED) { PK.accepted = false; PK.done = true; return 0; }
        return 0;
    }
    case WM_CLOSE:
        PK.done = true;
        return 0;
    }
    return DefWindowProcW(win, msg, wp, lp);
}

static bool PickFolder(HWND owner, wstring& out) {
    PK = PickState();
    PK.cur = NormalizeTarget(out);
    while (!PK.cur.empty() && !DirExists(PK.cur)) {
        const wstring parent = fs::path(PK.cur).parent_path().wstring();
        if (parent == PK.cur) break;
        PK.cur = parent;
    }
    const int cw = S(460), ch = S(342);
    RECT wr{ 0, 0, cw, ch };
    AdjustWindowRectEx(&wr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME);
    RECT ow;
    GetWindowRect(owner, &ow);
    const int x = ow.left + ((ow.right - ow.left) - (wr.right - wr.left)) / 2;
    const int y = ow.top + ((ow.bottom - ow.top) - (wr.bottom - wr.top)) / 2;
    PK.win = CreateWindowExW(WS_EX_DLGMODALFRAME, kPickClass, L"Папка установки",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, x, y, wr.right - wr.left, wr.bottom - wr.top,
        owner, nullptr, g_hInst, nullptr);
    if (!PK.win) return false;
    EnableWindow(owner, FALSE);
    ShowWindow(PK.win, SW_SHOW);
    SetForegroundWindow(PK.win);
    MSG m;
    while (!PK.done && GetMessageW(&m, nullptr, 0, 0)) {
        if (m.message == WM_KEYDOWN && GetAncestor(m.hwnd, GA_ROOT) == PK.win &&
            (m.wParam == VK_RETURN || m.wParam == VK_ESCAPE)) {
            SendMessageW(PK.win, WM_COMMAND,
                         MAKEWPARAM(m.wParam == VK_ESCAPE ? 204 : 203, BN_CLICKED), 0);
            continue;
        }
        if (!IsDialogMessageW(PK.win, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    if (PK.accepted) PK.chosen = PickChosen();   // the list control still exists here
    EnableWindow(owner, TRUE);
    if (IsWindow(PK.win)) DestroyWindow(PK.win);
    PK.win = nullptr;
    SetForegroundWindow(owner);
    if (!PK.accepted || PK.chosen.empty()) return false;
    out = PK.chosen;
    return true;
}

// ---------- uninstall window (same CS theme as the installer) ----------
static const wchar_t kUninstClass[] = L"CS16UninstallClass";
static HWND g_uwWnd = nullptr, g_uwPrimary = nullptr, g_uwCancel = nullptr;
static RECT UL_head, UL_accent, UL_logo, UL_title, UL_sub, UL_info;
static RECT UL_bar, UL_pct, UL_status, UL_detail, UL_report, UL_btnP, UL_btnC;
static volatile bool g_uwRunning = false, g_uwDone = false;
static wstring g_uwDest, g_uwReport;

static void UninstallLayout() {
    const int W = S(640), M = S(24), R = W - M;
    UL_head   = { 0, 0, W, S(104) };
    UL_accent = { 0, S(102), W, S(104) };
    UL_logo   = { (W - S(512)) / 2, S(16), (W - S(512)) / 2 + S(512), S(48) };
    UL_title  = { M, S(54), R, S(78) };
    UL_sub    = { M, S(78), R, S(98) };
    UL_info   = { M, S(114), R, S(134) };
    const int pctW = S(56);
    UL_bar    = { M, S(146), R - pctW - S(10), S(166) };
    UL_pct    = { R - pctW, S(146), R, S(166) };
    UL_status = { M, S(176), R, S(198) };
    UL_detail = { M, S(198), R, S(216) };
    UL_report = { M, S(226), R, S(438) };
    UL_btnC   = { R - S(116), S(454), R, S(490) };
    UL_btnP   = { R - S(116) - S(10) - S(160), S(454), R - S(116) - S(10), S(490) };
}

static void PaintUninstall(HWND w) {
    BufferPaint bp;
    bp.Begin(w);
    HDC hdc = bp.mem;
    RECT rc;
    GetClientRect(w, &rc);
    FillRect(hdc, &rc, g_brBg);
    FillRect(hdc, &UL_head, g_brHeader);
    HBRUSH accent = CreateSolidBrush(CLR_ACCENT);
    FillRect(hdc, &UL_accent, accent);
    DeleteObject(accent);

    if (g_hLogo) {
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP oldBmp = (HBITMAP)SelectObject(mem, g_hLogo);
        BitBlt(hdc, UL_logo.left, UL_logo.top, UL_logo.right - UL_logo.left,
               UL_logo.bottom - UL_logo.top, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldBmp);
        DeleteDC(mem);
    }

    DrawTextIn(hdc, g_fTitle, CLR_TEXT, UL_title, L"УДАЛЕНИЕ CS OPENCLIENT 1.6",
               DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    DrawTextIn(hdc, g_fSmall, CLR_SUBTEXT, UL_sub,
               L"Ярлыки • запись в списке программ • файлы игры • папка",
               DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    wstring info = L"Папка: " + g_uwDest;
    DrawTextIn(hdc, g_fBody, CLR_TEXT, UL_info, info.c_str(),
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);

    // progress bar
    HBRUSH panel = CreateSolidBrush(CLR_PANEL);
    FillRect(hdc, &UL_bar, panel);
    DeleteObject(panel);
    const int p = (int)InterlockedExchangeAdd(&g_progress, 0);
    if (p > S(2)) {
        RECT f = UL_bar;
        InflateRect(&f, -S(2), -S(2));
        f.right = f.left + (long)((f.right - f.left) * p / 1000);
        HBRUSH fill = CreateSolidBrush(CLR_PROG);
        FillRect(hdc, &f, fill);
        DeleteObject(fill);
        RECT hi = f;
        hi.bottom = hi.top + S(2);
        HBRUSH hiBr = CreateSolidBrush(CLR_PROG_HI);
        FillRect(hdc, &hi, hiBr);
        DeleteObject(hiBr);
    }
    HPEN border = CreatePen(PS_SOLID, 1, CLR_BORDER);
    HPEN oldPen = (HPEN)SelectObject(hdc, border);
    HBRUSH oldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, UL_bar.left, UL_bar.top, UL_bar.right + 1, UL_bar.bottom + 1);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(border);

    wchar_t pct[16];
    wsprintfW(pct, L"%d%%", p / 10);
    DrawTextIn(hdc, g_fPct, CLR_TEXT, UL_pct, pct, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    wstring statusCopy, detailCopy, reportCopy;
    EnterCriticalSection(&g_statusCS);
    statusCopy = g_status;
    detailCopy = g_detail;
    reportCopy = g_uwReport;
    LeaveCriticalSection(&g_statusCS);

    DrawTextIn(hdc, g_fBody, CLR_TEXT, UL_status, statusCopy.c_str(),
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (!detailCopy.empty())
        DrawTextIn(hdc, g_fSmall, CLR_SUBTEXT, UL_detail, detailCopy.c_str(),
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    if (!reportCopy.empty()) {
        HPEN line = CreatePen(PS_SOLID, 1, CLR_BORDER);
        HPEN op = (HPEN)SelectObject(hdc, line);
        MoveToEx(hdc, UL_report.left, UL_report.top - S(4), nullptr);
        LineTo(hdc, UL_report.right, UL_report.top - S(4));
        SelectObject(hdc, op);
        DeleteObject(line);
        DrawTextIn(hdc, g_fSmall, CLR_TEXT, UL_report, reportCopy.c_str(),
                   DT_LEFT | DT_TOP | DT_WORDBREAK);
    }

    auto paintBtn = [&](HWND h, const wchar_t* t, bool primary) {
        if (!h || !IsWindowVisible(h)) return;
        RECT wr;
        GetWindowRect(h, &wr);
        POINT pt{ wr.left, wr.top };
        ScreenToClient(w, &pt);
        RECT c{ pt.x, pt.y, pt.x + (wr.right - wr.left), pt.y + (wr.bottom - wr.top) };
        DrawButton(hdc, c, t, primary, false, !IsWindowEnabled(h), false);
    };
    paintBtn(g_uwPrimary, g_uwDone ? L"Закрыть" : L"Удалить", true);
    paintBtn(g_uwCancel, L"Отмена", false);

    bp.End();
}

static void BuildUninstallReport(const UninstallReport& rep, wstring& out) {
    wchar_t line[512];
    out.clear();

    wsprintfW(line, L"Файлов удалено: %u   (%s)\r\n", rep.files, FormatBytes(rep.bytes).c_str());
    out += line;
    wsprintfW(line, L"Папок удалено: %u\r\n", rep.dirs);
    out += line;
    if (rep.failed) {
        wsprintfW(line, L"Не удалось удалить: %u\r\n", rep.failed);
        out += line;
    }

    if (rep.links) {
        wsprintfW(line, L"\r\nЯрлыки — удалено %u:\r\n", rep.links);
        out += line;
        for (const auto& n : rep.linkNames) out += L"  • " + n + L"\r\n";
        if (rep.linkNames.size() < rep.links) out += L"  • папка меню «Пуск»\r\n";
    } else {
        out += L"\r\nЯрлыки: не найдены\r\n";
    }

    if (rep.keys) {
        wsprintfW(line, L"\r\nРеестр — удалено записей: %u:\r\n", rep.keys);
        out += line;
        for (const auto& n : rep.keyNames) out += L"  • " + n + L"\r\n";
    } else {
        out += L"\r\nРеестр: записей не найдено (портативная установка или уже удалено)\r\n";
    }

    out += L"\r\nПапка и uninstall.exe удаляются сразу после закрытия окна.";
    if (!rep.note.empty()) out += L"\r\n" + rep.note;
}

static void UninstallThread(HWND wnd) {
    UninstallReport rep;
    UninstallWork(g_uwDest, rep, true);

    wstring report;
    BuildUninstallReport(rep, report);

    EnterCriticalSection(&g_statusCS);
    g_uwReport = report;
    g_status = L"Удаление завершено.";
    g_detail = L"";
    LeaveCriticalSection(&g_statusCS);

    SetProgress(1000);
    g_uwDone = true;
    g_uwRunning = false;
    EnableWindow(g_uwPrimary, TRUE);
    SetWindowTextW(g_uwPrimary, L"Закрыть");
    EnableWindow(g_uwCancel, FALSE);
    SetFocus(g_uwPrimary);
    InvalidateRect(wnd, nullptr, TRUE);

    // the window stays open so the report can be read; the helper deletes the folder on exit
}

static LRESULT CALLBACK UninstallProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        CreateThemeResources();
        g_uiWnd = wnd;
        SendMessageW(wnd, WM_SETICON, ICON_BIG,
                     (LPARAM)LoadImageW(g_hInst, MAKEINTRESOURCE(1), IMAGE_ICON,
                                        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
        SendMessageW(wnd, WM_SETICON, ICON_SMALL,
                     (LPARAM)LoadImageW(g_hInst, MAKEINTRESOURCE(1), IMAGE_ICON,
                                        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
        UninstallLayout();
        g_uwPrimary = CreateWindowExW(0, L"BUTTON", L"Удалить",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            UL_btnP.left, UL_btnP.top, UL_btnP.right - UL_btnP.left, UL_btnP.bottom - UL_btnP.top,
            wnd, (HMENU)301, g_hInst, nullptr);
        g_uwCancel = CreateWindowExW(0, L"BUTTON", L"Отмена",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            UL_btnC.left, UL_btnC.top, UL_btnC.right - UL_btnC.left, UL_btnC.bottom - UL_btnC.top,
            wnd, (HMENU)302, g_hInst, nullptr);
        for (HWND h : { g_uwPrimary, g_uwCancel })
            SendMessageW(h, WM_SETFONT, (WPARAM)g_fBtn, TRUE);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        PaintUninstall(wnd);
        return 0;
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetBkColor(dc, CLR_BG);
        SetTextColor(dc, CLR_TEXT);
        return (LRESULT)g_brBg;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* di = (DRAWITEMSTRUCT*)lp;
        if (di->CtlType != ODT_BUTTON || !di->hwndItem) break;
        const wchar_t* txt = L"";
        bool primary = false;
        if (di->hwndItem == g_uwPrimary) { txt = g_uwDone ? L"Закрыть" : L"Удалить"; primary = true; }
        else if (di->hwndItem == g_uwCancel) txt = L"Отмена";
        else break;
        DrawButton(di->hDC, di->rcItem, txt, primary,
                   (di->itemState & ODS_SELECTED) != 0,
                   (di->itemState & ODS_DISABLED) != 0,
                   (di->itemState & ODS_FOCUS) != 0);
        return TRUE;
    }
    case WM_COMMAND: {
        const int id = LOWORD(wp);
        if (id == 301) {
            if (g_uwDone) { DestroyWindow(wnd); break; }
            if (g_uwRunning) break;
            g_uwRunning = true;
            g_abort = false;
            EnableWindow(g_uwPrimary, FALSE);
            SetStatus(L"Подготовка к удалению...");
            SetProgress(0);
            std::thread(UninstallThread, wnd).detach();
            break;
        }
        if (id == 302) {
            if (g_uwRunning && !g_uwDone) {
                if (MessageBoxW(wnd, L"Прервать удаление?", kProductName,
                                MB_YESNO | MB_ICONQUESTION) == IDYES) {
                    g_abort = true;
                    DestroyWindow(wnd);
                }
            } else {
                DestroyWindow(wnd);
            }
            break;
        }
        return 0;
    }
    case WM_CLOSE:
        if (g_uwRunning && !g_uwDone) {
            if (MessageBoxW(wnd, L"Прервать удаление?", kProductName,
                            MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
            g_abort = true;
        }
        DestroyWindow(wnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

static void RegisterUninstallClass(HINSTANCE hInst) {
    WNDCLASSW uc{};
    uc.lpfnWndProc = UninstallProc;
    uc.hInstance = hInst;
    uc.hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCE(1), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
    uc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    uc.hbrBackground = nullptr;
    uc.lpszClassName = kUninstClass;
    RegisterClassW(&uc);
}

static void ShowUninstallWindow(const wstring& dest) {
    g_uwDest = dest;
    g_uwDone = false;
    g_uwRunning = false;
    g_abort = false;
    g_progress = 0;
    // quick scan so the window can tell the user what is about to be removed
    unsigned files = 0;
    unsigned long long bytes = 0;
    {
        std::error_code ec;
        for (fs::recursive_directory_iterator it(dest, fs::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec)) {
            if (ec) { ec.clear(); continue; }
            std::error_code e2;
            if (it->is_regular_file(e2)) {
                ++files;
                bytes += (unsigned long long)it->file_size(e2);
            }
        }
    }

    wstring preview;
    if (files > 0) {
        wchar_t line[512];
        preview += L"Будет удалено:\r\n";
        wsprintfW(line, L"  • файлов игры: %u   (%s), включая uninstall.exe\r\n",
                  files, FormatBytes(bytes).c_str());
        preview += line;
        preview += L"  • ярлыки на рабочем столе и в меню «Пуск»\r\n";
        preview += L"  • запись «CS OpenClient 1.6» в списке программ Windows\r\n";
        preview += L"  • ключи реестра: HKCU\\" + wstring(kSetupKey) + L" и список программ";
    } else {
        preview = L"Файлы игры не найдены — будут удалены только ярлыки, запись в списке программ\r\n";
        preview += L"и ключи реестра.";
    }
    {
        EnterCriticalSection(&g_statusCS);
        g_status = (files > 0) ? L"Нажмите «Удалить», чтобы убрать игру с компьютера."
                               : L"Игра уже удалена или папка недоступна.";
        g_detail = L"";
        g_uwReport = preview;
        LeaveCriticalSection(&g_statusCS);
    }

    RECT wr{ 0, 0, S(640), S(506) };
    AdjustWindowRectEx(&wr, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE,
                       WS_EX_DLGMODALFRAME);
    const int wndW = wr.right - wr.left, wndH = wr.bottom - wr.top;
    const int x = (GetSystemMetrics(SM_CXSCREEN) - wndW) / 2;
    const int y = (GetSystemMetrics(SM_CYSCREEN) - wndH) / 2;

    HWND wnd = CreateWindowExW(WS_EX_DLGMODALFRAME, kUninstClass,
        L"Удаление CS OpenClient 1.6",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
        x, y, wndW, wndH, nullptr, nullptr, g_hInst, nullptr);
    if (!wnd) return;

    ShowWindow(wnd, SW_SHOW);
    UpdateWindow(wnd);
    SetFocus(g_uwPrimary);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN && GetAncestor(msg.hwnd, GA_ROOT) == wnd &&
            (msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE)) {
            SendMessageW(wnd, WM_COMMAND,
                         MAKEWPARAM(msg.wParam == VK_ESCAPE ? 302 : 301, BN_CLICKED), 0);
            continue;
        }
        if (!IsDialogMessageW(wnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    while (g_uwRunning) Sleep(30);
}

// ---------- window proc ----------
static LRESULT CALLBACK DlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        ComputeLayout();
        CreateThemeResources();
        g_uiWnd = dlg;
        SendMessageW(dlg, WM_SETICON, ICON_BIG,
                     (LPARAM)LoadImageW(g_hInst, MAKEINTRESOURCE(1), IMAGE_ICON,
                                        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
        SendMessageW(dlg, WM_SETICON, ICON_SMALL,
                     (LPARAM)LoadImageW(g_hInst, MAKEINTRESOURCE(1), IMAGE_ICON,
                                        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));

        wchar_t def[MAX_PATH]{};
        HKEY key;
        DWORD len = MAX_PATH * sizeof(wchar_t);
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kSetupKey, 0, KEY_READ, &key) == ERROR_SUCCESS) {
            RegQueryValueExW(key, L"InstallDir", nullptr, nullptr, (BYTE*)def, &len);
            RegCloseKey(key);
        }
        // a portable install keeps its path only in the app-list entry
        if (!def[0]) {
            DWORD len2 = MAX_PATH * sizeof(wchar_t);
            if (RegOpenKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, KEY_READ, &key) == ERROR_SUCCESS) {
                RegQueryValueExW(key, L"InstallLocation", nullptr, nullptr, (BYTE*)def, &len2);
                RegCloseKey(key);
            }
        }
        // remember whether the last install was portable
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, KEY_READ, &key) == ERROR_SUCCESS) {
            DWORD portableFlag = 0, cb = sizeof(portableFlag), type = 0;
            if (RegQueryValueExW(key, L"Portable", nullptr, &type, (BYTE*)&portableFlag, &cb) == ERROR_SUCCESS
                && type == REG_DWORD && portableFlag) {
                g_preferPortable = true;
            }
            RegCloseKey(key);
        }
        if (!def[0]) wcscpy_s(def, kDefaultDir);

        const int fieldH = L.edit.bottom - L.edit.top;
        const int textH  = S(21);
        g_hEdit = CreateWindowExW(0, L"EDIT", def,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            L.edit.left + S(2), L.edit.top + (fieldH - textH) / 2,
            (L.edit.right - L.edit.left) - S(4), textH,
            dlg, (HMENU)101, g_hInst, nullptr);
        SendMessageW(g_hEdit, WM_SETFONT, (WPARAM)g_fBody, TRUE);

        g_hBrowse = CreateWindowExW(0, L"BUTTON", L"Обзор",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            L.browse.left, L.browse.top, L.browse.right - L.browse.left, L.browse.bottom - L.browse.top,
            dlg, (HMENU)102, g_hInst, nullptr);

        g_hRadio1 = CreateWindowExW(0, L"BUTTON", L"С привязкой к реестру",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_GROUP | BS_OWNERDRAW,
            L.radio1.left, L.radio1.top, L.radio1.right - L.radio1.left, L.radio1.bottom - L.radio1.top,
            dlg, (HMENU)108, g_hInst, nullptr);

        g_hRadio2 = CreateWindowExW(0, L"BUTTON", L"Портативная установка",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            L.radio2.left, L.radio2.top, L.radio2.right - L.radio2.left, L.radio2.bottom - L.radio2.top,
            dlg, (HMENU)109, g_hInst, nullptr);
        g_optPortable = g_preferPortable;

        g_hChk1 = CreateWindowExW(0, L"BUTTON", L"Ярлыки на рабочем столе и в меню «Пуск»",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            L.chk1.left, L.chk1.top, L.chk1.right - L.chk1.left, L.chk1.bottom - L.chk1.top,
            dlg, (HMENU)106, g_hInst, nullptr);

        // breathing room inside the path field so the text does not touch the frame
        SendMessageW(g_hEdit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                     MAKELONG(S(8), S(8)));

        g_hInstall = CreateWindowExW(0, L"BUTTON", L"Установить",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            L.btnPrimary.left, L.btnPrimary.top, L.btnPrimary.right - L.btnPrimary.left,
            L.btnPrimary.bottom - L.btnPrimary.top, dlg, (HMENU)103, g_hInst, nullptr);

        g_hCancel = CreateWindowExW(0, L"BUTTON", L"Отмена",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            L.btnCancel.left, L.btnCancel.top, L.btnCancel.right - L.btnCancel.left,
            L.btnCancel.bottom - L.btnCancel.top, dlg, (HMENU)104, g_hInst, nullptr);

        for (HWND h : { g_hBrowse, g_hInstall, g_hCancel })
            SendMessageW(h, WM_SETFONT, (WPARAM)g_fBtn, TRUE);
        for (HWND h : { g_hRadio1, g_hRadio2, g_hChk1 })
            SendMessageW(h, WM_SETFONT, (WPARAM)g_fBody, TRUE);

        UpdateHint();
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        PaintDialog(dlg);
        return 0;
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetBkColor(dc, CLR_BG);
        SetTextColor(dc, CLR_TEXT);
        return (LRESULT)g_brBg;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetBkColor(dc, CLR_PANEL);
        SetTextColor(dc, CLR_TEXT);
        return (LRESULT)g_brPanel;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* di = (DRAWITEMSTRUCT*)lp;
        if (di->CtlType != ODT_BUTTON || !di->hwndItem) break;
        if (di->hwndItem == g_hRadio1 || di->hwndItem == g_hRadio2 || di->hwndItem == g_hChk1) {
            wchar_t text[256]{};
            GetWindowTextW(di->hwndItem, text, 256);
            const bool on = (di->hwndItem == g_hChk1) ? g_optShortcuts
                          : (di->hwndItem == g_hRadio1) ? !g_optPortable : g_optPortable;
            DrawSelector(di->hDC, di->rcItem, on, di->hwndItem != g_hChk1, text,
                         (di->itemState & ODS_DISABLED) == 0);
            return TRUE;
        }
        const wchar_t* txt = L"";
        bool primary = false;
        if (di->hwndItem == g_hBrowse) txt = g_done ? L"Открыть папку" : L"Обзор";
        else if (di->hwndItem == g_hInstall) { txt = PrimaryText(); primary = !g_done; }
        else if (di->hwndItem == g_hCancel) txt = g_done ? L"Закрыть" : L"Отмена";
        else break;
        DrawButton(di->hDC, di->rcItem, txt, primary,
                   (di->itemState & ODS_SELECTED) != 0,
                   (di->itemState & ODS_DISABLED) != 0,
                   (di->itemState & ODS_FOCUS) != 0);
        return TRUE;
    }
    case WM_COMMAND: {
        const int id = LOWORD(wp);
        if (id == 101 && HIWORD(wp) == EN_CHANGE) { UpdateHint(); break; }
        if (id == 106) {   // shortcuts checkbox
            g_optShortcuts = !g_optShortcuts;
            InvalidateRect(g_hChk1, nullptr, TRUE);
            break;
        }
        if (id == 108 || id == 109) {   // install mode
            g_optPortable = (id == 109);
            InvalidateRect(g_hRadio1, nullptr, TRUE);
            InvalidateRect(g_hRadio2, nullptr, TRUE);
            break;
        }
        switch (id) {
        case 102: { // Browse / open the game folder once installed
            if (g_done) {
                ShellExecuteW(nullptr, L"open", g_dest.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                break;
            }
            wchar_t sel[MAX_PATH]{};
            GetWindowTextW(g_hEdit, sel, MAX_PATH);
            wstring picked = sel;
            if (PickFolder(dlg, picked)) {
                SetWindowTextW(g_hEdit, NormalizeTarget(picked).c_str());
                UpdateHint();
            }
            break;
        }
        case 103: // Install / Run
            if (g_done) {
                wchar_t exe[MAX_PATH]{};
                GetWindowTextW(g_hEdit, exe, MAX_PATH);
                wstring cmd = wstring(exe) + L"\\hl.exe";
                ShellExecuteW(nullptr, L"open", cmd.c_str(), L"-game cstrike", exe, SW_SHOW);
                PostQuitMessage(0);
                break;
            }
            if (g_running) break;
            g_running = true;
            g_done = false;
            EnableWindow(g_hInstall, FALSE);
            EnableWindow(g_hCancel, TRUE);
            SetStatus(L"Копирование файлов...");
            SetDetail(L"");
            SetProgress(0);
            std::thread(InstallThread, dlg).detach();
            break;
        case 104: // Cancel
            if (g_running && !g_done) {
                if (MessageBoxW(dlg, L"Прервать установку?", kProductName,
                                MB_YESNO | MB_ICONQUESTION) == IDYES) {
                    g_abort = true;
                    PostQuitMessage(0);
                }
            }
            else
                PostQuitMessage(0);
            break;
        }
        return 0;
    }
    case WM_CLOSE:
        if (g_running && !g_done) {
            if (MessageBoxW(dlg, L"Прервать установку?", kProductName,
                            MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
            g_abort = true;
        }
        PostQuitMessage(0);
        return 0;
    case WM_DESTROY:
        if (g_hLogo) DeleteObject(g_hLogo);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(dlg, msg, wp, lp);
}

// uninstall.exe (copied into the game folder) and "setup.exe -uninstall" both uninstall
static bool IsUninstallMode() {
    int argc = 0;
    if (wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        for (int i = 1; i < argc; ++i) {
            if (_wcsicmp(argv[i], L"-uninstall") == 0) { LocalFree(argv); return true; }
        }
        LocalFree(argv);
    }
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    wstring name = fs::path(self).filename().wstring();
    for (auto& ch : name) ch = (wchar_t)towlower(ch);
    return name == L"uninstall.exe";
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    g_hInst = hInst;
    InitializeCriticalSection(&g_statusCS);

    // per-monitor DPI awareness when available, so text stays crisp
    if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        typedef BOOL (WINAPI *SetCtx_t)(void*);
        auto pSetCtx = (SetCtx_t)GetProcAddress(user32, "SetProcessDpiAwarenessContext");
        typedef BOOL (WINAPI *SetAware_t)();
        auto pSetAware = (SetAware_t)GetProcAddress(user32, "SetProcessDPIAware");
        if (pSetCtx && pSetCtx((void*)-4)) { /* PER_MONITOR_AWARE_V2 */ }
        else if (pSetAware) pSetAware();
    }
    {
        HDC screen = GetDC(nullptr);
        if (screen) { g_dpi = GetDeviceCaps(screen, LOGPIXELSX); ReleaseDC(nullptr, screen); }
        if (g_dpi < 96) g_dpi = 96;
    }

    // uninstall mode: themed window with a report of what was removed
    if (IsUninstallMode()) {
        const bool silent = wcsstr(GetCommandLineW(), L"-silent") != nullptr;
        if (!silent) RegisterUninstallClass(hInst);
        RunUninstall(silent);
        DeleteCriticalSection(&g_statusCS);
        return 0;
    }

    ReadPayloadIndex();
    ScanSource();
    if (!g_embedded) {
        const wstring src = ExeDir();
        if (!DirExists(src + SepStr() + L"game_data")) {
            MessageBoxW(nullptr, L"Рядом с setup.exe нет папки game_data, и внутри самого файла данных игры нет.\n"
                                 L"Возьмите полный setup.exe из комплекта поставки.",
                        L"Ошибка", MB_ICONERROR);
            return 1;
        }
    }

    ComputeLayout();

    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = hInst;
    wc.hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCE(1), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"CS16SetupClass";
    RegisterClassW(&wc);

    WNDCLASSW pc{};
    pc.lpfnWndProc = PickProc;
    pc.hInstance = hInst;
    pc.hIcon = wc.hIcon;
    pc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    pc.hbrBackground = nullptr;
    pc.lpszClassName = kPickClass;
    RegisterClassW(&pc);

    RegisterUninstallClass(hInst);

    RECT wr{ 0, 0, S(BASE_W), S(BASE_H) };
    AdjustWindowRectEx(&wr, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE, WS_EX_DLGMODALFRAME);
    const int wndW = wr.right - wr.left, wndH = wr.bottom - wr.top;
    const int x = (GetSystemMetrics(SM_CXSCREEN) - wndW) / 2;
    const int y = (GetSystemMetrics(SM_CYSCREEN) - wndH) / 2;

    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"CS16SetupClass",
        L"Установка CS OpenClient 1.6",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
        x, y, wndW, wndH, nullptr, nullptr, hInst, nullptr);
    if (!dlg) return 1;

    // subclass the main window with our proc
    SetWindowLongPtrW(dlg, GWLP_WNDPROC, (LONG_PTR)DlgProc);
    DlgProc(dlg, WM_CREATE, 0, 0);

    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        // Enter = the main button, Esc = cancel
        if (msg.message == WM_KEYDOWN && (msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE) &&
            GetAncestor(msg.hwnd, GA_ROOT) == dlg) {
            SendMessageW(dlg, WM_COMMAND,
                         MAKEWPARAM(msg.wParam == VK_ESCAPE ? 104 : 103, BN_CLICKED), 0);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    // the installer thread touches UI state; let it finish before the process exits
    while (g_running) Sleep(30);

    DeleteCriticalSection(&g_statusCS);
    return 0;
}
