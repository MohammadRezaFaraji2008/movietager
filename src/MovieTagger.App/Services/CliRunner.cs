using MovieTagger.Data;

namespace MovieTagger.Services;

/// <summary>
///   MovieTagger.exe --set-status "path" "status"
///   MovieTagger.exe --set-status-list "listfile" "status"   (UTF-8, one path per line; file is deleted afterwards)
/// </summary>
public static class CliRunner
{
    public static int Run(string[] a)
    {
        try
        {
            switch (a[0])
            {
                case "--set-status" when a.Length >= 3:
                    return Set(new[] { a[1] }, a[2]);
                case "--set-status-list" when a.Length >= 3:
                    var lines = File.ReadAllLines(a[1]).Where(l => l.Length > 0).ToArray();
                    try { File.Delete(a[1]); } catch { }
                    return Set(lines, a[2]);
                default:
                    Log("Unknown arguments: " + string.Join(' ', a));
                    return 2;
            }
        }
        catch (Exception ex) { Log(ex.ToString()); return 1; }
    }

    static int Set(string[] paths, string status)
    {
        status = status.Trim().ToLowerInvariant();
        if (!Statuses.IsValid(status)) { Log("Invalid status: " + status); return 2; }
        var ok = paths.Where(p => VideoExt.Is(p) && File.Exists(p)).ToList();
        Repo.SetStatuses(ok, status);
        if (ok.Count != paths.Length) Log($"Skipped {paths.Length - ok.Count} unsupported/missing file(s).");
        return ok.Count == paths.Length ? 0 : 3;
    }

    static void Log(string msg)
    {
        try
        {
            Directory.CreateDirectory(Db.Dir);
            File.AppendAllText(Path.Combine(Db.Dir, "cli.log"), $"{DateTime.Now:s} {msg}{Environment.NewLine}");
        }
        catch { }
    }
}
