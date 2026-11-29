using System.Runtime.InteropServices;

namespace MovieTagger.Services;

public static class ShellNotify
{
    const uint SHCNE_UPDATEITEM = 0x00002000;
    const uint SHCNF_PATHW = 0x0005;          // Unicode path (SHCNF_PATH is the ANSI variant)
    const uint SHCNF_FLUSHNOWAIT = 0x2000;

    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    static extern void SHChangeNotify(uint wEventId, uint uFlags, string dwItem1, IntPtr dwItem2);

    public static void Update(string path)
    {
        try { SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, path, IntPtr.Zero); }
        catch { /* never fatal */ }
    }
}
