using System.Windows;

namespace MovieTagger;

public partial class ContactWindow : Window
{
    public const string DeveloperId = "MRF_DEV";

    public ContactWindow() => InitializeComponent();

    void Copy_Click(object sender, RoutedEventArgs e)
    {
        try { Clipboard.SetText(DeveloperId); } catch { }
    }
}
