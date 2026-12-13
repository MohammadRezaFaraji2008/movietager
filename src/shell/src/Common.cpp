#include "Common.h"
#include <shlobj.h>
#include <shlwapi.h>
#include <winsqlite/winsqlite3.h>
#include <cstring>
#include <iterator>

namespace mt {
namespace {

std::string ToUtf8(const std::wstring& w)
{
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

Status ParseText(const unsigned char* t)
{
    if (!t) return Status::Unseen;
    const char* s = reinterpret_cast<const char*>(t);
    if (!strcmp(s, "seen"))     return Status::Seen;
    if (!strcmp(s, "watching")) return Status::Watching;
    if (!strcmp(s, "dropped"))  return Status::Dropped;
    return Status::Unseen;
}

struct Conn {
    sqlite3* db = nullptr;
    Conn()
    {
        std::wstring p = LocalDataDir() + L"\\data.db";
        if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) return;
        if (sqlite3_open_v2(ToUtf8(p).c_str(), &db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
            if (db) sqlite3_close(db);
            db = nullptr;
            return;
        }
        sqlite3_busy_timeout(db, 250);   // never stall Explorer
    }
    ~Conn() { if (db) sqlite3_close(db); }
};

struct Stmt {
    sqlite3_stmt* s = nullptr;
    ~Stmt() { if (s) sqlite3_finalize(s); }
};

}  // namespace

std::wstring LocalDataDir()
{
    PWSTR p = nullptr;
    std::wstring r;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p)) && p) r = p;
    CoTaskMemFree(p);
    return r + L"\\MovieTagger";
}

std::wstring ModuleDir()
{
    wchar_t buf[MAX_PATH * 2] = {};
    GetModuleFileNameW(ModuleHandle(), buf, (DWORD)std::size(buf));
    PathRemoveFileSpecW(buf);
    return buf;
}

Status LookupByPath(const std::wstring& path)
{
    try {
        Conn c;
        if (!c.db) return Status::Unseen;
        Stmt st;
        if (sqlite3_prepare_v2(c.db, "SELECT status FROM files WHERE path=?1 COLLATE NOCASE LIMIT 1", -1, &st.s, nullptr) != SQLITE_OK)
            return Status::Unseen;
        sqlite3_bind_text16(st.s, 1, path.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(st.s) == SQLITE_ROW) return ParseText(sqlite3_column_text(st.s, 0));
    } catch (...) {}
    return Status::Unseen;
}

// The thumbnail handler is stream-initialised (process-isolated, safest for Explorer), so it only
// knows file name + size + mtime, not the full path. Match on those.
Status LookupByIdentity(const std::wstring& name, unsigned long long size, long long mtime)
{
    try {
        Conn c;
        if (!c.db) return Status::Unseen;
        Stmt st;

        if (!name.empty()) {
            std::wstring pat = L"%\\";
            for (wchar_t ch : name) {
                if (ch == L'%' || ch == L'_' || ch == L'^') pat.push_back(L'^');
                pat.push_back(ch);
            }
            if (sqlite3_prepare_v2(c.db,
                    "SELECT status FROM files WHERE size=?1 AND path LIKE ?2 ESCAPE '^' "
                    "ORDER BY (mtime=?3) DESC, updated_at DESC LIMIT 1", -1, &st.s, nullptr) != SQLITE_OK)
                return Status::Unseen;
            sqlite3_bind_int64(st.s, 1, (sqlite3_int64)size);
            sqlite3_bind_text16(st.s, 2, pat.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int64(st.s, 3, mtime);
            if (sqlite3_step(st.s) == SQLITE_ROW) return ParseText(sqlite3_column_text(st.s, 0));
            return Status::Unseen;
        }

        // No name from the stream: accept only an unambiguous size+mtime match.
        if (sqlite3_prepare_v2(c.db, "SELECT status FROM files WHERE size=?1 AND mtime=?2 LIMIT 2", -1, &st.s, nullptr) != SQLITE_OK)
            return Status::Unseen;
        sqlite3_bind_int64(st.s, 1, (sqlite3_int64)size);
        sqlite3_bind_int64(st.s, 2, mtime);
        Status found = Status::Unseen;
        int rows = 0;
        while (sqlite3_step(st.s) == SQLITE_ROW) { ++rows; found = ParseText(sqlite3_column_text(st.s, 0)); }
        return rows == 1 ? found : Status::Unseen;
    } catch (...) {}
    return Status::Unseen;
}

}  // namespace mt
