namespace MovieTagger.Data;

public static class Scanner
{
    static readonly EnumerationOptions Opt = new()
    {
        RecurseSubdirectories = true,
        IgnoreInaccessible = true,
        AttributesToSkip = FileAttributes.System | FileAttributes.Temporary,
    };

    /// <summary>Recursive scan. Keeps existing statuses; drops rows of files that vanished from a reachable folder.</summary>
    public static void Scan(IReadOnlyList<string> folders)
    {
        var existing = Repo.LoadAll();
        using var c = Db.Open();
        foreach (var folder in folders)
        {
            if (!Directory.Exists(folder)) continue;   // unplugged drive etc. -> leave rows alone
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            using var tx = c.BeginTransaction();

            using (var up = c.CreateCommand())
            {
                up.Transaction = tx;
                up.CommandText = @"INSERT INTO files(path,size,mtime,status,updated_at) VALUES($p,$s,$m,'unseen',$u)
ON CONFLICT(path) DO UPDATE SET size=$s, mtime=$m";
                foreach (var f in Directory.EnumerateFiles(folder, "*", Opt))
                {
                    if (!VideoExt.Is(f)) continue;
                    FileInfo fi;
                    try { fi = new FileInfo(f); if (!fi.Exists) continue; } catch { continue; }
                    up.Parameters.Clear();
                    up.Parameters.AddWithValue("$p", fi.FullName);
                    up.Parameters.AddWithValue("$s", fi.Length);
                    up.Parameters.AddWithValue("$m", Repo.UnixSeconds(fi.LastWriteTimeUtc));
                    up.Parameters.AddWithValue("$u", Repo.NowMs());
                    up.ExecuteNonQuery();
                    seen.Add(fi.FullName);
                }
            }

            var prefix = PathUtil.Prefix(folder);
            using (var del = c.CreateCommand())
            {
                del.Transaction = tx;
                del.CommandText = "DELETE FROM files WHERE path=$p";
                foreach (var row in existing)
                {
                    if (!row.Path.StartsWith(prefix, StringComparison.OrdinalIgnoreCase) || seen.Contains(row.Path)) continue;
                    del.Parameters.Clear();
                    del.Parameters.AddWithValue("$p", row.Path);
                    del.ExecuteNonQuery();
                }
            }
            tx.Commit();
        }
    }
}
