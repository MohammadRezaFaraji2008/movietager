using MovieTagger.Services;

namespace MovieTagger;

public static class Program
{
    // Custom entry point: CLI invocations (from the Explorer menu) never spin up WPF.
    [STAThread]
    public static int Main(string[] args)
    {
        if (args.Length > 0 && args[0].StartsWith("--"))
            return CliRunner.Run(args);

        var app = new App();
        app.InitializeComponent();
        return app.Run();
    }
}
