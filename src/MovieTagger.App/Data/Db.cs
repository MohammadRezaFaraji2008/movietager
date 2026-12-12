using Microsoft.Data.Sqlite;

namespace MovieTagger.Data;

public static class Db
{
    public static readonly string Dir =
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "MovieTagger");
    public static readonly string FilePath = Path.Combine(Dir, "data.db");

    public static SqliteConnection Open()
    {
        Directory.CreateDirectory(Dir);
        var cs = new SqliteConnectionStringBuilder { DataSource = FilePath, Pooling = false }.ToString();
        var c = new SqliteConnection(cs);
        c.Open();
        using var cmd = c.CreateCommand();
        cmd.CommandText = @"
PRAGMA busy_timeout=5000;
PRAGMA journal_mode=WAL;
PRAGMA synchronous=NORMAL;
CREATE TABLE IF NOT EXISTS files(
  id INTEGER PRIMARY KEY,
  path TEXT UNIQUE NOT NULL COLLATE NOCASE,
  size INTEGER NOT NULL,
  mtime INTEGER NOT NULL,
  status TEXT NOT NULL DEFAULT 'unseen',
  updated_at INTEGER NOT NULL DEFAULT 0);
CREATE INDEX IF NOT EXISTS idx_files_size ON files(size);
CREATE TABLE IF NOT EXISTS folders(path TEXT PRIMARY KEY COLLATE NOCASE);";
        cmd.ExecuteNonQuery();
        return c;
    }
}
