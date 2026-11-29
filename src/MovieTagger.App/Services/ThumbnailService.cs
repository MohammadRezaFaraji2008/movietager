using System.Security.Cryptography;
using System.Text;
using System.Windows.Media.Imaging;
using MovieTagger.Data;
using Windows.Media.Editing;
using Windows.Storage;

namespace MovieTagger.Services;

/// <summary>
/// Manager-side thumbnails. Deliberately NOT routed through the shell, because the shell would return
/// our own badged thumbnail (and cache it). Frames are grabbed at ~10% and cached on disk.
/// </summary>
public static class ThumbnailService
{
    static readonly SemaphoreSlim Gate = new(3);
    static readonly string CacheDir = Path.Combine(Db.Dir, "thumbs");

    public static async Task<BitmapImage?> GetAsync(string path, long size, long mtime)
    {
        await Gate.WaitAsync();
        try
        {
            Directory.CreateDirectory(CacheDir);
            var key = Convert.ToHexString(SHA1.HashData(Encoding.UTF8.GetBytes($"{path}|{size}|{mtime}")));
            var cached = Path.Combine(CacheDir, key + ".thumb");
            if (!File.Exists(cached))
            {
                var bytes = await RenderAsync(path);
                if (bytes is null) return null;
                await File.WriteAllBytesAsync(cached, bytes);
            }
            var bi = new BitmapImage();
            bi.BeginInit();
            bi.CacheOption = BitmapCacheOption.OnLoad;
            bi.DecodePixelWidth = 400;
            bi.UriSource = new Uri(cached);
            bi.EndInit();
            bi.Freeze();
            return bi;
        }
        catch { return null; }
        finally { Gate.Release(); }
    }

    static async Task<byte[]?> RenderAsync(string path)
    {
        try
        {
            var file = await StorageFile.GetFileFromPathAsync(path);
            var clip = await MediaClip.CreateFromFileAsync(file);
            var comp = new MediaComposition();
            comp.Clips.Add(clip);
            var at = TimeSpan.FromTicks(clip.OriginalDuration.Ticks / 10);
            using var stream = await comp.GetThumbnailAsync(at, 480, 270, VideoFramePrecision.NearestKeyFrame);
            using var ms = new MemoryStream();
            await stream.AsStreamForRead().CopyToAsync(ms);
            return ms.ToArray();
        }
        catch { return null; }   // codec missing etc. -> tile shows without image
    }
}
