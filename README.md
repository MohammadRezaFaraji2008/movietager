# MovieTagger

Tag movie files (`.mp4 .mkv .avi .mov .wmv .webm .m4v .flv`) as **seen** (green), **watching** (yellow),
**dropped** (gray) or **unseen** (no badge). The badge is drawn in the top-right corner of the file's
thumbnail in Explorer. Windows 11 x64, single user. Free/open-source stack only.

## Layout
```
src/MovieTagger.App/   C# .NET 8 WPF manager (MVVM, CommunityToolkit.Mvvm, Microsoft.Data.Sqlite) + CLI
src/shell/             C++17 in-proc COM DLL: IThumbnailProvider + IExplorerCommand (CMake, WRL, winsqlite3)
package/               Sparse MSIX manifest (modern Win11 context menu) + assets
scripts/               build.ps1, install.ps1, uninstall.ps1, clear-thumbcache.ps1
```

## Build
Prerequisites: .NET 8 SDK, Visual Studio 2022 Build Tools (Desktop C++ workload + Windows 11 SDK), CMake.
```
powershell -ExecutionPolicy Bypass -File scripts\build.ps1
```
## Build on GitHub (no local toolchain)
Push the repo to GitHub: `.github/workflows/build.yml` builds everything on a Windows runner. Download the
`MovieTagger-win-x64` artifact from the Actions tab, unzip, then run `scripts\install.ps1` (below).
The Windows 11 SDK (makeappx/signtool) is needed on the PC where you install.

## Install / remove (elevated PowerShell)
```
powershell -ExecutionPolicy Bypass -File scripts\install.ps1 -RestartExplorer
powershell -ExecutionPolicy Bypass -File scripts\uninstall.ps1
```
Install copies to `C:\Program Files\MovieTagger`, registers the thumbnail provider (HKLM, per extension),
adds the classic-menu fallback `SystemFileAssociations\<ext>\shell\MovieTagger`, and installs a
self-signed sparse MSIX (cert `CN=MovieTagger`, trusted in LocalMachine\TrustedPeople) for the modern menu.

## Data & CLI
- DB: `%LOCALAPPDATA%\MovieTagger\data.db` (WAL). `files(id, path UNIQUE, size, mtime, status, updated_at)`
  plus a `folders` table for the manager. `path` is `COLLATE NOCASE`; an index on `size` was added.
- `MovieTagger.exe --set-status "<path>" "<status>"`
- `MovieTagger.exe --set-status-list "<utf8 list file>" "<status>"` (used for multi-selection)
- After each write: `SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, path, NULL)`.
- Contact Us: button in the sidebar of the manager (developer ID MRF_DEV).
- CLI errors go to `%LOCALAPPDATA%\MovieTagger\cli.log`.

## Design notes (where the implementation refines the spec)
1. **Stream-initialised thumbnail handler.** `IInitializeWithStream` keeps the handler process-isolated
   (safest for Explorer) but gives no full path, so the badge status is looked up by *file name + size
   (+ mtime as tie-break)*. Two identical-size, identical-name copies in different folders would share a status.
2. **Fallback is a delegate, not `IShellItemImageFactory`.** Calling the shell for the same file would
   re-enter our own handler (infinite recursion), and Explorer never chains to the previous handler.
   The installer therefore records the original handler's CLSID (`HKLM\SOFTWARE\MovieTagger\Fallback`);
   for *unseen* files, or if Media Foundation decoding fails, the DLL calls that handler with the same stream.
   If everything fails it returns `E_FAIL` (Explorer shows the generic icon). All paths are wrapped in `try/catch(...)`.
3. **Manager thumbnails are generated separately** (WinRT `MediaComposition`, disk-cached) so they are never
   double-badged or stale; the manager draws its own badge.
4. **Thumbnail cache.** Explorer keys cached thumbnails by file identity + last-modified time. A DB change
   does not alter either, so the badge may not refresh until the cache entry is evicted even though
   `SHChangeNotify` is sent. `scripts\clear-thumbcache.ps1` flushes it. The structural fix is a property
   handler exposing `System.ThumbnailCacheId` derived from the status (not implemented).
5. Unseen files keep the system thumbnail (usually 16:9); badged files are square-cropped, per spec.
6. Classic-menu fallback launches one process per file (Explorer limits this to ~15 selected files);
   the modern menu uses the list-file path and has no such limit.

## Troubleshooting
- No badge: check `HKLM\SOFTWARE\Classes\.mp4\ShellEx\{e357fccd-a995-4576-b01f-234630154e96}` points to
  `{5B0D7F52-3C1A-4E8B-9A64-2F1E8C7D4A10}`, and that thumbnails (not icons) are enabled in Folder Options.
  A ProgID that defines its own thumbnail handler can win over the extension key on some systems.
- `.mkv`/HEVC thumbnails need the matching Media Foundation codecs/extensions installed.
- Menu missing: `Get-AppxPackage MovieTagger` must list the package; re-run `install.ps1`.
- To uninstall cleanly while Explorer holds the DLL: run `uninstall.ps1`, then sign out/in.
