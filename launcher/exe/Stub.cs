// Halo: DCE small .exe launchers, C# twin of stub.c (#317, Lead 2026-11-12): built by tools/build_launcher_exe.py with Windows' own C# compiler
// (csc.exe of .NET Framework 4.x, part of Windows 10 / 11) when there is no MinGW gcc + windres yet, so a fresh PC gets dc-halo.exe before SETUP installs
// MSYS2. Same targets, same behaviour, same DCE_STUB_DRYRUN lines as stub.c (tests/test_launcher_exe.py compares the two); C# 5 (what csc 4.x reads).
//   /define:TARGET_LAUNCHER (+ STUB_CONSOLE), TARGET_EDITOR, TARGET_REPOS; /target:winexe or exe; /win32icon + /win32manifest as stub.rc.
using System;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

static class Stub {
#if TARGET_LAUNCHER
    const string NAME = "Halo: DCE launcher";
    const string LOG_NAME = "launcher-last.txt";
    const string NEEDS = "import tkinter";
    const string NEEDS_TEXT = "This Python has no Tk (tkinter), which the launcher window needs.\n\nInstall Python 3 from python.org with \"tcl/tk and IDLE\" ticked, or run dc-halo-cli.exe status in a terminal.";
#elif TARGET_EDITOR
    const string NAME = "dce-map-editor";
    const string LOG_NAME = "map-editor-last.txt";
    const string NEEDS = "import PySide6, numpy, PIL";
    const string NEEDS_TEXT = "dce-map-editor needs a few Python packages. Install them with:\n\n    python -m pip install PySide6-Essentials PyOpenGL numpy pillow";
#elif TARGET_REPOS
    const string NAME = "Halo: DCE source repos";
#else
#error "build with /define:TARGET_LAUNCHER, TARGET_EDITOR or TARGET_REPOS"
#endif
    const string DOWNLOAD_URL = "https://www.python.org/downloads/";
    static string root;

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern int MessageBoxW(IntPtr hwnd, string text, string caption, uint type);
    [DllImport("kernel32.dll")]
    static extern uint GetConsoleProcessList(uint[] ids, uint count);

    static bool Dryrun() { return Environment.GetEnvironmentVariable("DCE_STUB_DRYRUN") == "1"; }

    static void Problem(string text, bool offerDownload) {
#if STUB_CONSOLE
        Console.Error.WriteLine(text);
        if (offerDownload) Console.Error.WriteLine(DOWNLOAD_URL);
#else
        if (offerDownload) {
            if (MessageBoxW(IntPtr.Zero, text + "\n\nOpen the Python download page now?", NAME, 0x4 | 0x30) == 6)
                Process.Start(DOWNLOAD_URL);
        } else {
            MessageBoxW(IntPtr.Zero, text, NAME, 0x30);
        }
#endif
    }

    // The arguments after the program name, exactly as typed (quotes kept).
    static string RestOfCommandLine() {
        string p = Environment.CommandLine;
        int i = 0;
        if (p.Length > 0 && p[0] == '"') {
            for (i = 1; i < p.Length && p[i] != '"'; i++) { }
            if (i < p.Length) i++;
        } else {
            while (i < p.Length && p[i] != ' ' && p[i] != '\t') i++;
        }
        while (i < p.Length && (p[i] == ' ' || p[i] == '\t')) i++;
        return p.Substring(i);
    }

#if !TARGET_REPOS
    // name (py.exe, python.exe) in the PATH folders, in PATH order; null when not found.
    static string OnPath(string name) {
        string path = Environment.GetEnvironmentVariable("PATH") ?? "";
        foreach (string raw in path.Split(';')) {
            string dir = raw.Trim('"').TrimEnd('\\', '/');
            if (dir.Length == 0) continue;
            string full = dir + "\\" + name;
            if (File.Exists(full)) return full;
        }
        return null;
    }

    static int ProbeLimitMs() {   // 20 s; DCE_STUB_PROBE_MS (tests) shortens it
        int ms;
        return int.TryParse(Environment.GetEnvironmentVariable("DCE_STUB_PROBE_MS"), out ms) && ms > 0 ? ms : 20000;
    }

    // Run a command with no window, its stdout read; the exit code, or -1 when it could not start or took longer than the limit (then its tree goes).
    static int RunQuiet(string exe, string args, out string output) {
        output = "";
        var psi = new ProcessStartInfo(exe, args) { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true,
                                                    WorkingDirectory = root };
        Process p;
        try { p = Process.Start(psi); } catch (Exception) { return -1; }
        var text = new StringBuilder();
        var reader = new Thread(() => { try { text.Append(p.StandardOutput.ReadToEnd()); } catch (Exception) { } }) { IsBackground = true };
        reader.Start();
        p.StandardError.ReadToEndAsync();
        if (!p.WaitForExit(ProbeLimitMs())) {   // too long: the tree goes (py.exe starts python.exe), and the answer does not count
            try { Process.Start(new ProcessStartInfo("taskkill", "/T /F /PID " + p.Id) { UseShellExecute = false, CreateNoWindow = true }).WaitForExit(); }
            catch (Exception) { }
            return -1;
        }
        if (!reader.Join(2000)) return -1;
        output = text.ToString();
        return p.ExitCode;
    }

    // Python 3's own python.exe: py -3, then python, each run once; null when none answered.
    static string FindPython() {
        string[] names = { "py.exe", "python.exe" }, flags = { "-3 ", "" };
        for (int i = 0; i < 2; i++) {
            string exe = OnPath(names[i]);
            if (exe == null) continue;
            string output;
            if (RunQuiet(exe, flags[i] + "-c \"import sys; sys.exit(1) if sys.version_info < (3, 12) else sys.stdout.buffer.write(sys.executable.encode())\"", out output) != 0)
                continue;
            string python = output.TrimEnd('\n', '\r', ' ');
            if (python.Length > 0 && File.Exists(python)) return python;
        }
        // #317: winget's Python 3.12 (dc-halo.bat installs it for this user) when its folder is not on PATH yet: run it the same way
        string local = Environment.GetEnvironmentVariable("LOCALAPPDATA");
        if (string.IsNullOrEmpty(local)) return null;
        string winget = local + "\\Programs\\Python\\Python312\\python.exe";
        if (!File.Exists(winget)) return null;
        string answer;
        if (RunQuiet(winget, "-c \"import sys; sys.exit(1) if sys.version_info < (3, 12) else sys.stdout.buffer.write(sys.executable.encode())\"", out answer) != 0)
            return null;
        answer = answer.TrimEnd('\n', '\r', ' ');
        return answer.Length > 0 && File.Exists(answer) ? answer : null;
    }
#endif

#if STUB_CONSOLE
    // A double-clicked console exe owns its console: keep the text readable after a failure, as the .bat files did with pause.
    static void PauseIfOwnConsole(int code) {
        if (code != 0 && GetConsoleProcessList(new uint[2], 2) == 1) {
            Console.Error.Write("\nPress Enter to close this window.");
            Console.ReadLine();
        }
    }
#endif

    static int Start(string exe, string args, bool hidden, string log) {
        string cmd = "\"" + exe + "\" " + args;
        if (exe == "powershell") cmd = exe + " " + args;
        if (Dryrun()) {
            Console.Out.Write("run: " + cmd + "\n");
            Console.Out.Flush();
            return 0;
        }
        var psi = new ProcessStartInfo(exe, args) { UseShellExecute = false, CreateNoWindow = hidden, WorkingDirectory = root };
        StreamWriter outLog = null;
        if (log != null) {   // a window program has no console: its error text goes to the log, read when it stops with an error
            try {
                outLog = new StreamWriter(new FileStream(log, FileMode.Append, FileAccess.Write, FileShare.ReadWrite));
                outLog.Write("\r\n== " + DateTime.Now.ToString("yyyy-MM-dd HH:mm") + " ==\r\n");
                outLog.Flush();
                psi.RedirectStandardOutput = psi.RedirectStandardError = true;
            } catch (Exception) { outLog = null; }
        }
        Process p;
        try { p = Process.Start(psi); }
        catch (Exception) { if (outLog != null) outLog.Dispose(); Problem("Could not start Python.", false); return 1; }
        if (outLog != null) {
            var w = TextWriter.Synchronized(outLog);
            p.OutputDataReceived += (s, e) => { if (e.Data != null) w.Write(e.Data + "\r\n"); };
            p.ErrorDataReceived += (s, e) => { if (e.Data != null) w.Write(e.Data + "\r\n"); };
            p.BeginOutputReadLine();
            p.BeginErrorReadLine();
        }
        p.WaitForExit();
        int code = p.ExitCode;
        if (outLog != null) outLog.Dispose();
        if (code != 0 && log != null)
            Problem(NAME + " stopped with an error.\n\nWhat it said is in:\n" + log, false);
        return code;
    }

    static int Run() {
        root = Path.GetDirectoryName(Process.GetCurrentProcess().MainModule.FileName);
        string args = RestOfCommandLine();
#if TARGET_REPOS
        string script = root + "\\tools\\setup-repos.ps1";
        if (!File.Exists(script)) { Problem("tools\\setup-repos.ps1 is not beside this exe: keep it in the dc-halo folder.", false); return 1; }
        return Start("powershell", "-NoProfile -ExecutionPolicy Bypass -File \"" + script + "\" " + args, false, null);
#else
        if (!File.Exists(root + "\\launcher\\launcher.py")) { Problem("launcher\\launcher.py is not beside this exe: keep it in the dc-halo folder.", false); return 1; }
        string python = FindPython();
        if (python == null) {
            Problem("Python 3.12 or newer was not found. Install it from python.org (tick \"Add python.exe to PATH\"), then start this again.", true);
            return 9;
        }
        if (Dryrun()) Console.Out.Write("python: " + python + "\n");
#if !STUB_CONSOLE
        string ignored;
        if (RunQuiet(python, "-c \"" + NEEDS + "\"", out ignored) != 0) { Problem(NEEDS_TEXT, false); return 1; }
#endif
#if TARGET_LAUNCHER
        string target = "\"" + root + "\\launcher\\launcher.py\"";
#else
        string target = "-m tools.mapeditor";
#endif
#if STUB_CONSOLE
        return Start(python, target + " " + args, false, null);
#else
        // pythonw.exe beside the python.exe that answered: no console window; without one, python.exe with no window
        string pythonw = Path.Combine(Path.GetDirectoryName(python), "pythonw.exe");
        if (!File.Exists(pythonw)) pythonw = python;
        // the log folder rule of the launcher (FLYCAST_LOG_DIR default): dc-halo-logs beside the repo folder
        string logdir = Path.Combine(Path.GetDirectoryName(root) ?? root, "dc-halo-logs");
        try { Directory.CreateDirectory(logdir); } catch (Exception) { }
        return Start(pythonw, target + " " + args, true, Dryrun() ? null : Path.Combine(logdir, LOG_NAME));
#endif
#endif
    }

#if STUB_CONSOLE
    static int Main() {
        int code = Run();
        PauseIfOwnConsole(code);
        return code;
    }
#else
    [STAThread]
    static int Main() { return Run(); }
#endif
}
