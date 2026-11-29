// IExplorerCommand: "MovieTagger" submenu (Seen / Watching / Dropped / Unseen) for the Win11 context menu.
// Reads the DB read-only for the check mark; all writes are delegated to MovieTagger.exe.
#include "Common.h"
#include <wrl.h>
#include <wrl/module.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <vector>

using namespace Microsoft::WRL;

namespace {

struct Item { const wchar_t* title; const wchar_t* arg; mt::Status st; };
const Item kItems[4] = {
    {L"Seen",     L"seen",     mt::Status::Seen},
    {L"Watching", L"watching", mt::Status::Watching},
    {L"Dropped",  L"dropped",  mt::Status::Dropped},
    {L"Unseen",   L"unseen",   mt::Status::Unseen},
};

std::vector<std::wstring> PathsOf(IShellItemArray* a, DWORD cap)
{
    std::vector<std::wstring> v;
    if (!a) return v;
    DWORD n = 0;
    if (FAILED(a->GetCount(&n))) return v;
    for (DWORD i = 0; i < n && i < cap; ++i) {
        ComPtr<IShellItem> it;
        if (FAILED(a->GetItemAt(i, &it))) continue;
        PWSTR p = nullptr;
        if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) v.emplace_back(p);
        CoTaskMemFree(p);
    }
    return v;
}

bool WriteUtf8Lines(const std::wstring& file, const std::vector<std::wstring>& lines)
{
    std::string buf;
    for (auto& l : lines) {
        int n = WideCharToMultiByte(CP_UTF8, 0, l.c_str(), (int)l.size(), nullptr, 0, nullptr, nullptr);
        std::string s(n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, l.c_str(), (int)l.size(), s.data(), n, nullptr, nullptr);
        buf += s; buf += '\n';
    }
    HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    bool ok = WriteFile(h, buf.data(), (DWORD)buf.size(), &w, nullptr) && w == buf.size();
    CloseHandle(h);
    return ok;
}

HRESULT Launch(std::wstring cmdLine, const std::wstring& exe)
{
    STARTUPINFOW si{}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmdLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return HRESULT_FROM_WIN32(GetLastError());
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return S_OK;
}

class StatusCommand : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IExplorerCommand>
{
public:
    HRESULT RuntimeClassInitialize(int idx) { idx_ = idx; return S_OK; }

    IFACEMETHODIMP GetTitle(IShellItemArray*, PWSTR* name) override { return SHStrDupW(kItems[idx_].title, name); }
    IFACEMETHODIMP GetIcon(IShellItemArray*, PWSTR* icon) override { *icon = nullptr; return E_NOTIMPL; }
    IFACEMETHODIMP GetToolTip(IShellItemArray*, PWSTR* tip) override { *tip = nullptr; return E_NOTIMPL; }
    IFACEMETHODIMP GetCanonicalName(GUID* g) override { *g = GUID_NULL; return S_OK; }
    IFACEMETHODIMP GetFlags(EXPCMDFLAGS* f) override { *f = ECF_DEFAULT; return S_OK; }
    IFACEMETHODIMP EnumSubCommands(IEnumExplorerCommand** e) override { *e = nullptr; return E_NOTIMPL; }

    IFACEMETHODIMP GetState(IShellItemArray* sel, BOOL, EXPCMDSTATE* state) override
    {
        *state = ECS_ENABLED;
        try {
            auto paths = PathsOf(sel, 64);
            if (paths.empty()) return S_OK;
            for (auto& p : paths)
                if (mt::LookupByPath(p) != kItems[idx_].st) return S_OK;
            *state = (EXPCMDSTATE)(ECS_ENABLED | ECS_CHECKBOX | ECS_CHECKED);
        } catch (...) {}
        return S_OK;
    }

    IFACEMETHODIMP Invoke(IShellItemArray* sel, IBindCtx*) override
    {
        try {
            auto paths = PathsOf(sel, 5000);
            if (paths.empty()) return S_OK;
            const std::wstring exe = mt::ModuleDir() + L"\\MovieTagger.exe";
            std::wstring cmd;
            if (paths.size() == 1) {
                cmd = L"\"" + exe + L"\" --set-status \"" + paths[0] + L"\" " + kItems[idx_].arg;
            } else {
                wchar_t dir[MAX_PATH], tmp[MAX_PATH];
                if (!GetTempPathW(MAX_PATH, dir) || !GetTempFileNameW(dir, L"mtg", 0, tmp)) return E_FAIL;
                if (!WriteUtf8Lines(tmp, paths)) return E_FAIL;
                cmd = L"\"" + exe + L"\" --set-status-list \"" + tmp + L"\" " + kItems[idx_].arg;
            }
            return Launch(cmd, exe);
        } catch (...) { return E_FAIL; }
    }

private:
    int idx_ = 0;
};

class EnumCommands : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IEnumExplorerCommand>
{
public:
    HRESULT RuntimeClassInitialize()
    {
        for (int i = 0; i < 4; ++i) {
            ComPtr<IExplorerCommand> c;
            HRESULT hr = Make<StatusCommand>(i).As(&c);
            if (FAILED(hr)) return hr;
            v_.push_back(c);
        }
        return S_OK;
    }
    IFACEMETHODIMP Next(ULONG celt, IExplorerCommand** out, ULONG* fetched) override
    {
        ULONG n = 0;
        while (n < celt && i_ < v_.size()) { v_[i_].CopyTo(&out[n]); ++i_; ++n; }
        if (fetched) *fetched = n;
        return n == celt ? S_OK : S_FALSE;
    }
    IFACEMETHODIMP Skip(ULONG c) override { i_ = std::min<size_t>(i_ + c, v_.size()); return i_ < v_.size() ? S_OK : S_FALSE; }
    IFACEMETHODIMP Reset() override { i_ = 0; return S_OK; }
    IFACEMETHODIMP Clone(IEnumExplorerCommand** e) override { *e = nullptr; return E_NOTIMPL; }
private:
    std::vector<ComPtr<IExplorerCommand>> v_;
    size_t i_ = 0;
};

}  // namespace

class __declspec(uuid("A8E4C1B7-6D2F-4F93-8B15-7C3E9D0A2B64")) MovieTaggerCommand
    : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IExplorerCommand>
{
public:
    IFACEMETHODIMP GetTitle(IShellItemArray*, PWSTR* name) override { return SHStrDupW(L"MovieTagger", name); }
    IFACEMETHODIMP GetIcon(IShellItemArray*, PWSTR* icon) override { *icon = nullptr; return E_NOTIMPL; }
    IFACEMETHODIMP GetToolTip(IShellItemArray*, PWSTR* tip) override { *tip = nullptr; return E_NOTIMPL; }
    IFACEMETHODIMP GetCanonicalName(GUID* g) override { *g = GUID_NULL; return S_OK; }
    IFACEMETHODIMP GetState(IShellItemArray*, BOOL, EXPCMDSTATE* s) override { *s = ECS_ENABLED; return S_OK; }
    IFACEMETHODIMP Invoke(IShellItemArray*, IBindCtx*) override { return E_NOTIMPL; }
    IFACEMETHODIMP GetFlags(EXPCMDFLAGS* f) override { *f = ECF_HASSUBCOMMANDS; return S_OK; }
    IFACEMETHODIMP EnumSubCommands(IEnumExplorerCommand** e) override
    {
        *e = nullptr;
        try {
            auto en = Make<EnumCommands>();
            if (!en) return E_OUTOFMEMORY;
            return en.CopyTo(e);
        } catch (...) { return E_FAIL; }
    }
};

CoCreatableClass(MovieTaggerCommand);
