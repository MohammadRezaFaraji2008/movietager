using System.Windows;

namespace MovieTagger;

public partial class App : Application
{
    public App()
    {
        DispatcherUnhandledException += (_, e) =>
        {
            try { File.AppendAllText(Path.Combine(Data.Db.Dir, "app.log"), DateTime.Now + " " + e.Exception + Environment.NewLine); } catch { }
            e.Handled = true;
        };
    }
}
