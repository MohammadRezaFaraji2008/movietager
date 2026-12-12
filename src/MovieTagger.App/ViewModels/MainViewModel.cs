using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Diagnostics;
using System.Windows;
using System.Windows.Data;
using System.Windows.Threading;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using MovieTagger.Data;
using MovieTagger.Services;

namespace MovieTagger.ViewModels;

public partial class MainViewModel : ObservableObject
{
    readonly Dictionary<string, MovieItem> _map = new(StringComparer.OrdinalIgnoreCase);
    (long, long) _stamp;
    readonly DispatcherTimer _timer;

    public ObservableCollection<MovieItem> Items { get; } = new();
    public ObservableCollection<string> Folders { get; } = new();
    public ICollectionView View { get; }
    public List<MovieItem> Selected { get; } = new();

    [ObservableProperty] private string statusFilter = "all";
    [ObservableProperty] private string search = "";
    [ObservableProperty] private string? selectedFolder;
    [ObservableProperty] private string info = "";
    [ObservableProperty] private bool busy;

    partial void OnStatusFilterChanged(string value) => Refresh();
    partial void OnSearchChanged(string value) => Refresh();

    public MainViewModel()
    {
        View = CollectionViewSource.GetDefaultView(Items);
        View.SortDescriptions.Add(new SortDescription(nameof(MovieItem.Name), ListSortDirection.Ascending));
        View.Filter = Match;
        try
        {
            foreach (var f in Repo.LoadFolders()) Folders.Add(f);
            LoadFromDb();
        }
        catch (Exception ex) { Info = ex.Message; }

        // Picks up changes made through the Explorer context menu (CLI).
        _timer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(2) };
        _timer.Tick += (_, _) => Poll();
        _timer.Start();
    }

    bool Match(object o)
    {
        var m = (MovieItem)o;
        if (StatusFilter != "all" && m.Status != StatusFilter) return false;
        return Search.Length == 0 || m.Name.Contains(Search, StringComparison.OrdinalIgnoreCase);
    }

    void Refresh()
    {
        View.Refresh();
        Info = $"{View.Cast<object>().Count()} of {Items.Count} movies";
    }

    void Poll()
    {
        try { if (Repo.Stamp() != _stamp) LoadFromDb(); } catch { }
    }

    void LoadFromDb()
    {
        var rows = Repo.LoadAll();
        var prefixes = Folders.Select(PathUtil.Prefix).ToList();
        var keep = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

        using (View.DeferRefresh())
        {
            foreach (var r in rows)
            {
                if (!prefixes.Any(p => r.Path.StartsWith(p, StringComparison.OrdinalIgnoreCase))) continue;
                keep.Add(r.Path);
                if (_map.TryGetValue(r.Path, out var it)) it.Status = r.Status;
                else
                {
                    it = new MovieItem(r.Path, r.Size, r.Mtime, r.Status);
                    _map[r.Path] = it;
                    Items.Add(it);
                    _ = LoadThumb(it);
                }
            }
            foreach (var gone in _map.Keys.Where(k => !keep.Contains(k)).ToList())
            {
                Items.Remove(_map[gone]);
                _map.Remove(gone);
            }
        }
        _stamp = Repo.Stamp();
        Refresh();
    }

    static async Task LoadThumb(MovieItem it)
    {
        var bmp = await ThumbnailService.GetAsync(it.Path, it.Size, it.Mtime);
        if (bmp is not null) it.Thumbnail = bmp;
    }

    [RelayCommand]
    private async Task AddFolder()
    {
        var dlg = new Microsoft.Win32.OpenFolderDialog { Title = "Add a movie folder" };
        if (dlg.ShowDialog() != true) return;
        var f = PathUtil.NormalizeFolder(dlg.FolderName);
        if (Folders.Contains(f, StringComparer.OrdinalIgnoreCase)) return;
        Repo.AddFolder(f);
        Folders.Add(f);
        await Rescan();
    }

    [RelayCommand]
    private void RemoveFolder()
    {
        if (SelectedFolder is null) return;
        Repo.RemoveFolder(SelectedFolder);
        Folders.Remove(SelectedFolder);
        LoadFromDb();
    }

    [RelayCommand]
    private async Task Rescan()
    {
        if (Busy) return;
        Busy = true;
        Info = "Scanning…";
        try
        {
            var list = Folders.ToList();
            await Task.Run(() => Scanner.Scan(list));
            LoadFromDb();
        }
        catch (Exception ex) { Info = "Scan failed: " + ex.Message; }
        finally { Busy = false; }
    }

    [RelayCommand]
    private void SetStatus(string? status)
    {
        if (status is null || Selected.Count == 0) return;
        var targets = Selected.ToList();
        try
        {
            Repo.SetStatuses(targets.Select(t => t.Path), status);
            foreach (var t in targets) t.Status = status;
            Refresh();
        }
        catch (Exception ex) { Info = "Could not set status: " + ex.Message; }
    }

    [RelayCommand]
    private void ContactUs()
    {
        new ContactWindow { Owner = Application.Current?.MainWindow }.ShowDialog();
    }

    [RelayCommand]
    private void Open()
    {
        if (Selected.Count == 0) return;
        try { Process.Start(new ProcessStartInfo(Selected[0].Path) { UseShellExecute = true }); } catch { }
    }

    [RelayCommand]
    private void ShowInExplorer()
    {
        if (Selected.Count == 0) return;
        try { Process.Start("explorer.exe", $"/select,\"{Selected[0].Path}\""); } catch { }
    }
}
