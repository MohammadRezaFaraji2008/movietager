using Microsoft.Data.Sqlite;
using MovieTagger.Services;

namespace MovieTagger.Data;

public sealed record MovieRow(string Path, long Size, long Mtime, string Status);

public static class Repo
{
    public static long NowMs() => DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();

    public static long UnixSeconds(DateTime utc) =>
        new DateTimeOffset(DateTime.SpecifyKind(utc, DateTimeKind.Utc)).ToUnixTimeSeconds();

    /// <summary>The single write path used by the CLI and the manager UI.</summary>
    public static List<string> SetStatuses(IEnumerable<string> paths, string status)
    {
        if (!Statuses.IsValid(status)) throw new ArgumentException("Invalid status: " + status);
        var done = new List<string>();
        using (var c = Db.Open())
        using (var tx = c.BeginTransaction())
        {
            using var cmd = c.CreateCommand();
            cmd.Transaction = tx;
            cmd.CommandText = @"INSERT INTO files(path,size,mtime,status,updated_at) VALUES($p,$s,$m,$st,$u)
ON CONFLICT(path) DO UPDATE SET size=$s, mtime=$m, status=$st, updated_at=$u";
            foreach (var path in paths)
            {
                var fi = new FileInfo(path);
                if (!fi.Exists) continue;
                cmd.Parameters.Clear();
                cmd.Parameters.AddWithValue("$p", fi.FullName);
                cmd.Parameters.AddWithValue("$s", fi.Length);
                cmd.Parameters.AddWithValue("$m", UnixSeconds(fi.LastWriteTimeUtc));
                cmd.Parameters.AddWithValue("$st", status);
                cmd.Parameters.AddWithValue("$u", NowMs());
                cmd.ExecuteNonQuery();
                done.Add(fi.FullName);
            }
            tx.Commit();
        }
        foreach (var d in done) ShellNotify.Update(d);
        return done;
    }

    public static List<MovieRow> LoadAll()
    {
        var list = new List<MovieRow>();
        using var c = Db.Open();
        using var cmd = c.CreateCommand();
        cmd.CommandText = "SELECT path,size,mtime,status FROM files";
        using var r = cmd.ExecuteReader();
        while (r.Read()) list.Add(new MovieRow(r.GetString(0), r.GetInt64(1), r.GetInt64(2), r.GetString(3)));
        return list;
    }

    public static (long MaxUpdated, long Count) Stamp()
    {
        using var c = Db.Open();
        using var cmd = c.CreateCommand();
        cmd.CommandText = "SELECT COALESCE(MAX(updated_at),0), COUNT(*) FROM files";
        using var r = cmd.ExecuteReader();
        r.Read();
        return (r.GetInt64(0), r.GetInt64(1));
    }

    public static List<string> LoadFolders()
    {
        var list = new List<string>();
        using var c = Db.Open();
        using var cmd = c.CreateCommand();
        cmd.CommandText = "SELECT path FROM folders ORDER BY path";
        using var r = cmd.ExecuteReader();
        while (r.Read()) list.Add(r.GetString(0));
        return list;
    }

    public static void AddFolder(string folder)
    {
        using var c = Db.Open();
        using var cmd = c.CreateCommand();
        cmd.CommandText = "INSERT OR IGNORE INTO folders(path) VALUES($p)";
        cmd.Parameters.AddWithValue("$p", folder);
        cmd.ExecuteNonQuery();
    }

    /// <summary>Removes the folder and its untagged rows. Tagged rows are kept so Explorer badges survive.</summary>
    public static void RemoveFolder(string folder)
    {
        using var c = Db.Open();
        using var cmd = c.CreateCommand();
        cmd.CommandText = @"DELETE FROM folders WHERE path=$p;
DELETE FROM files WHERE status='unseen' AND path LIKE $like ESCAPE '^';";
        cmd.Parameters.AddWithValue("$p", folder);
        cmd.Parameters.AddWithValue("$like", PathUtil.EscapeLike(PathUtil.Prefix(folder)) + "%");
        cmd.ExecuteNonQuery();
    }
}
