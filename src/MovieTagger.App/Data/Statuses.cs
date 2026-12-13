namespace MovieTagger.Data;

public static class Statuses
{
    public const string Seen = "seen", Watching = "watching", Dropped = "dropped", Unseen = "unseen";
    public static readonly string[] All = { Seen, Watching, Dropped, Unseen };
    public static bool IsValid(string? s) => s is not null && Array.IndexOf(All, s) >= 0;
}

public static class VideoExt
{
    public static readonly HashSet<string> Set = new(StringComparer.OrdinalIgnoreCase)
        { ".mp4", ".mkv", ".avi", ".mov", ".wmv", ".webm", ".m4v", ".flv" };
    public static bool Is(string path) => Set.Contains(Path.GetExtension(path));
}

public static class PathUtil
{
    public static string NormalizeFolder(string f) => Path.TrimEndingDirectorySeparator(Path.GetFullPath(f));
    public static string Prefix(string folder) => folder.EndsWith((char)92) ? folder : folder + (char)92;
    public static string EscapeLike(string s) => s.Replace("^", "^^").Replace("%", "^%").Replace("_", "^_");
}
