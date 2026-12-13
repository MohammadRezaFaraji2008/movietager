using System.Windows;
using System.Windows.Media;
using CommunityToolkit.Mvvm.ComponentModel;
using MovieTagger.Data;

namespace MovieTagger.ViewModels;

public partial class MovieItem : ObservableObject
{
    static Brush B(byte r, byte g, byte b) { var br = new SolidColorBrush(Color.FromRgb(r, g, b)); br.Freeze(); return br; }
    static readonly Brush Green = B(46, 184, 92), Yellow = B(245, 197, 24), Gray = B(128, 132, 140);

    public MovieItem(string path, long size, long mtime, string status)
    {
        Path = path; Size = size; Mtime = mtime; this.status = status;
    }

    public string Path { get; }
    public long Size { get; }
    public long Mtime { get; }
    public string Name => System.IO.Path.GetFileNameWithoutExtension(Path);

    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(BadgeBrush))]
    [NotifyPropertyChangedFor(nameof(BadgeGlyph))]
    [NotifyPropertyChangedFor(nameof(BadgeVisibility))]
    private string status;

    [ObservableProperty] private ImageSource? thumbnail;

    public Brush BadgeBrush => Status switch
    {
        Statuses.Seen => Green, Statuses.Watching => Yellow, Statuses.Dropped => Gray, _ => Brushes.Transparent
    };
    public string BadgeGlyph => Status switch
    {
        Statuses.Seen => "\u2713", Statuses.Watching => "\u23F8", Statuses.Dropped => "\u2014", _ => ""
    };
    public Visibility BadgeVisibility => Status == Statuses.Unseen ? Visibility.Collapsed : Visibility.Visible;
}
