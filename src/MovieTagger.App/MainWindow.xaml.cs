using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using MovieTagger.ViewModels;

namespace MovieTagger;

public partial class MainWindow : Window
{
    readonly MainViewModel _vm = new();

    public MainWindow()
    {
        InitializeComponent();
        DataContext = _vm;
        Loaded += (_, _) => _vm.RescanCommand.Execute(null);
    }

    void Grid_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        _vm.Selected.Clear();
        _vm.Selected.AddRange(MovieGrid.SelectedItems.Cast<MovieItem>());
    }

    // Right-click selects the tile under the cursor (unless it is already part of the selection).
    void Grid_RightDown(object sender, MouseButtonEventArgs e)
    {
        var el = e.OriginalSource as DependencyObject;
        while (el != null && el is not ListBoxItem)
            el = el is Visual || el is System.Windows.Media.Media3D.Visual3D ? VisualTreeHelper.GetParent(el) : LogicalTreeHelper.GetParent(el);
        if (el is ListBoxItem li && !li.IsSelected)
        {
            MovieGrid.SelectedItems.Clear();
            li.IsSelected = true;
        }
    }

    void Grid_DoubleClick(object sender, MouseButtonEventArgs e)
    {
        if ((e.OriginalSource as DependencyObject) is { } d && FindItem(d) is not null)
            _vm.OpenCommand.Execute(null);
    }

    static ListBoxItem? FindItem(DependencyObject? el)
    {
        while (el != null && el is not ListBoxItem)
            el = el is Visual ? VisualTreeHelper.GetParent(el) : LogicalTreeHelper.GetParent(el);
        return el as ListBoxItem;
    }
}
