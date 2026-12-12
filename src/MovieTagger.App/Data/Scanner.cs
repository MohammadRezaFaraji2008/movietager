using System.IO;

namespace MovieTagger.Data;

public static class Scanner
{
    // Manual recursion (skips reparse points/junctions, ignores unreadable folders).
    static IEnumerable<string> EnumerateFiles(string root)
    {
        var stack = new Stack<string>();
        stack.Push(root);
        while (stack.Count > 0)
        {
            var dir = stack.Pop();
            string[] files = Array.Empty<string>();
            string[] subs = Array.Empty<string>();
            try { files = Directory.GetFiles(dir); } catch { }
            try { subs = Directory.GetDirectories(dir); } catch { }
            foreach (var f in files) yield return f;
            foreach (var d in subs)
            {
                try { if ((File.GetAttributes(d) & FileAttributes.ReparsePoint) != 0) continue; }
                catch { continue; }
                stack.Push(d);
            }
        }
    }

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
                foreach (var f in EnumerateFiles(folder))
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
