/* Halo: DCE small .exe launchers (her ask 2026-11-06: real .exe files with the Halo H icon in place of the .bat files; Lead's plan).
 * One source, built four times by tools/build_launcher_exe.py (-D TARGET_*, -mwindows or -mconsole):
 *   dc-halo.exe         TARGET_LAUNCHER, window: pythonw launcher\launcher.py (the launcher window), no console
 *   dc-halo-cli.exe     TARGET_LAUNCHER + STUB_CONSOLE: python launcher\launcher.py <args> in this terminal, its exit code
 *   dce-map-editor.exe  TARGET_EDITOR, window: pythonw -m tools.mapeditor <args> from the repo folder
 *   setup-repos.exe     TARGET_REPOS + STUB_CONSOLE: powershell tools\setup-repos.ps1 (no Python)
 * The stub only finds Python and starts the repo's own scripts: a launcher update or a git pull needs no new exe. The repo is the exe's folder.
 * Python: py -3, then python, each looked up on PATH and RUN (the Microsoft Store stub and a py launcher without Python 3 are on PATH but fail);
 * the one that answers prints its own sys.executable, which is what is started. The .bat files stay as fallbacks.
 * DCE_STUB_DRYRUN=1 (tests): print the interpreter and the command line, start nothing. */
#define __USE_MINGW_ANSI_STDIO 0   /* msvcrt's own printf family: 31 KB in place of 73 KB with MinGW's */
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <wchar.h>

#define BIG 32768
#define DOWNLOAD_URL L"https://www.python.org/downloads/"

#if defined(TARGET_LAUNCHER)
#define NAME L"Halo: DCE launcher"
#define LOG_NAME L"launcher-last.txt"
#define NEEDS L"import tkinter"
#define NEEDS_TEXT L"This Python has no Tk (tkinter), which the launcher window needs.\n\nInstall Python 3 from python.org with \"tcl/tk and IDLE\" ticked, or run dc-halo-cli.exe status in a terminal."
#elif defined(TARGET_EDITOR)
#define NAME L"dce-map-editor"
#define LOG_NAME L"map-editor-last.txt"
#define NEEDS L"import PySide6, numpy, PIL"
#define NEEDS_TEXT L"dce-map-editor needs a few Python packages. Install them with:\n\n    python -m pip install PySide6-Essentials PyOpenGL numpy pillow"
#elif defined(TARGET_REPOS)
#define NAME L"Halo: DCE source repos"
#else
#error "build with -DTARGET_LAUNCHER, -DTARGET_EDITOR or -DTARGET_REPOS"
#endif

static wchar_t root[MAX_PATH];

static int dryrun(void) {
    wchar_t v[8];
    return GetEnvironmentVariableW(L"DCE_STUB_DRYRUN", v, 8) > 0 && v[0] == L'1';
}

static void problem(const wchar_t *text, int offer_download) {
#ifdef STUB_CONSOLE
    fwprintf(stderr, L"%ls\n", text);
    if (offer_download) fwprintf(stderr, L"%ls\n", DOWNLOAD_URL);
#else
    if (offer_download) {
        wchar_t msg[2048];
        swprintf(msg, 2048, L"%ls\n\nOpen the Python download page now?", text);
        if (MessageBoxW(NULL, msg, NAME, MB_YESNO | MB_ICONWARNING) == IDYES)
            ShellExecuteW(NULL, L"open", DOWNLOAD_URL, NULL, NULL, SW_SHOWNORMAL);
    } else {
        MessageBoxW(NULL, text, NAME, MB_OK | MB_ICONWARNING);
    }
#endif
}

/* The arguments after the program name, exactly as typed (quotes kept). */
static const wchar_t *rest_of_command_line(void) {
    const wchar_t *p = GetCommandLineW();
    if (*p == L'"') {
        for (p++; *p && *p != L'"'; p++) {}
        if (*p) p++;
    } else {
        while (*p && *p != L' ' && *p != L'\t') p++;
    }
    while (*p == L' ' || *p == L'\t') p++;
    return p;
}

static int file_exists(const wchar_t *path) {
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

#ifndef TARGET_REPOS
/* name (py.exe, python.exe) in the PATH folders, in PATH order; 1 when found. */
static int on_path(const wchar_t *name, wchar_t *out) {
    static wchar_t path[BIG];
    DWORD n = GetEnvironmentVariableW(L"PATH", path, BIG);
    if (!n || n >= BIG) return 0;
    for (wchar_t *dir = path, *next; dir && *dir; dir = next) {
        next = wcschr(dir, L';');
        if (next) *next++ = 0;
        size_t len = wcslen(dir);
        if (len && dir[0] == L'"') { dir++; len--; }
        if (len && dir[len - 1] == L'"') dir[--len] = 0;
        while (len && (dir[len - 1] == L'\\' || dir[len - 1] == L'/')) dir[--len] = 0;
        if (!len) continue;
        swprintf(out, MAX_PATH, L"%ls\\%ls", dir, name);
        if (file_exists(out)) return 1;
    }
    return 0;
}

/* The probe's output, read by a thread of its own: the wait below keeps its time limit even when the child never closes the pipe. On the heap,
 * because a reader stuck after a timeout is left behind (never touching the caller's buffer). */
typedef struct { HANDLE rd; DWORD got; char text[4096]; } probe_read_t;

static DWORD WINAPI probe_reader(LPVOID arg) {
    probe_read_t *r = arg;
    DWORD n;
    while (r->got + 1 < sizeof r->text && ReadFile(r->rd, r->text + r->got, (DWORD)sizeof r->text - 1 - r->got, &n, NULL) && n) r->got += n;
    return 0;
}

static DWORD probe_limit_ms(void) {   /* 20 s; DCE_STUB_PROBE_MS (tests) shortens it */
    wchar_t v[16];
    DWORD n = GetEnvironmentVariableW(L"DCE_STUB_PROBE_MS", v, 16);
    long ms = n && n < 16 ? wcstol(v, NULL, 10) : 0;
    return ms > 0 ? (DWORD)ms : 20000;
}

/* Run a command with no window and its stdout read into `out`; the exit code, or -1 when it could not start or took longer than the limit.
 * The child runs in a job: at the limit the whole tree goes (py.exe starts python.exe, which would keep the pipe open). */
static int run_quiet(wchar_t *cmd, char *out, DWORD cap) {
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE rd, wr;
    out[0] = 0;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE job = CreateJobObjectW(NULL, NULL);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim;
        ZeroMemory(&lim, sizeof lim);
        lim.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &lim, sizeof lim);
    }
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi;
    BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, root, &si, &pi);
    CloseHandle(wr);
    if (!ok) { CloseHandle(rd); if (job) CloseHandle(job); return -1; }
    if (job) AssignProcessToJobObject(job, pi.hProcess);
    ResumeThread(pi.hThread);
    probe_read_t *r = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *r);
    HANDLE reader = r ? (r->rd = rd, CreateThread(NULL, 0, probe_reader, r, 0, NULL)) : NULL;
    DWORD code = (DWORD)-1;
    if (WaitForSingleObject(pi.hProcess, probe_limit_ms()) == WAIT_OBJECT_0) {
        GetExitCodeProcess(pi.hProcess, &code);
    } else {   /* too long: the tree goes, and the answer does not count */
        if (job) TerminateJobObject(job, 1);
        TerminateProcess(pi.hProcess, 1);
        code = (DWORD)-1;
    }
    if (job) CloseHandle(job);   /* KILL_ON_JOB_CLOSE: anything the child left behind goes with it, so the pipe closes */
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    if (reader && WaitForSingleObject(reader, 2000) == WAIT_OBJECT_0) {
        DWORD n = r->got < cap ? r->got : cap - 1;
        memcpy(out, r->text, n);
        out[n] = 0;
        CloseHandle(reader);
        CloseHandle(rd);
        HeapFree(GetProcessHeap(), 0, r);
    } else {   /* a reader still stuck: left as it is (its memory too); no answer */
        if (reader) { CancelSynchronousIo(reader); CloseHandle(reader); }
        if (!r) CloseHandle(rd);
        code = (DWORD)-1;
    }
    return (int)code;
}

/* Python 3's own python.exe: py -3, then python, each run once; 1 when one answered. */
static int find_python(wchar_t *python) {
    static const wchar_t *const names[] = {L"py.exe", L"python.exe"};
    static const wchar_t *const flags[] = {L"-3 ", L""};
    for (int i = 0; i < 2; i++) {
        wchar_t exe[MAX_PATH], cmd[2 * MAX_PATH];
        char out[4096];
        if (!on_path(names[i], exe)) continue;
        swprintf(cmd, 2 * MAX_PATH, L"\"%ls\" %ls-c \"import sys; sys.exit(1) if sys.version_info < (3, 12) else sys.stdout.buffer.write(sys.executable.encode())\"", exe, flags[i]);
        if (run_quiet(cmd, out, sizeof out) != 0) continue;
        char *end = out + strlen(out);
        while (end > out && (end[-1] == '\n' || end[-1] == '\r' || end[-1] == ' ')) *--end = 0;
        if (!*out || !MultiByteToWideChar(CP_UTF8, 0, out, -1, python, MAX_PATH)) continue;
        if (file_exists(python)) return 1;
    }
    /* #317: winget's Python 3.12 (dc-halo.bat installs it for this user) when its folder is not on PATH yet: run it the same way */
    wchar_t local[MAX_PATH], exe[MAX_PATH], cmd[2 * MAX_PATH];
    char out[4096];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    if (!n || n >= MAX_PATH) return 0;
    swprintf(exe, MAX_PATH, L"%ls\\Programs\\Python\\Python312\\python.exe", local);
    if (!file_exists(exe)) return 0;
    swprintf(cmd, 2 * MAX_PATH, L"\"%ls\" -c \"import sys; sys.exit(1) if sys.version_info < (3, 12) else sys.stdout.buffer.write(sys.executable.encode())\"", exe);
    if (run_quiet(cmd, out, sizeof out) != 0) return 0;
    char *end = out + strlen(out);
    while (end > out && (end[-1] == '\n' || end[-1] == '\r' || end[-1] == ' ')) *--end = 0;
    return *out && MultiByteToWideChar(CP_UTF8, 0, out, -1, python, MAX_PATH) && file_exists(python);
}

#ifndef STUB_CONSOLE
static int has_packages(const wchar_t *python) {
    wchar_t cmd[2 * MAX_PATH];
    char out[4096];
    swprintf(cmd, 2 * MAX_PATH, L"\"%ls\" -c \"%ls\"", python, NEEDS);
    return run_quiet(cmd, out, sizeof out) == 0;
}
#endif
#endif

#ifdef STUB_CONSOLE
/* A double-clicked console exe owns its console: keep the text readable after a failure, as the .bat files did with pause. */
static void pause_if_own_console(int code) {
    DWORD ids[2];
    if (code && GetConsoleProcessList(ids, 2) == 1) {
        fwprintf(stderr, L"\nPress Enter to close this window.");
        getwchar();
    }
}
#endif

static int start(wchar_t *cmd, int hidden, const wchar_t *log) {
    if (dryrun()) {
        wprintf(L"run: %ls\n", cmd);
        fflush(stdout);
        return 0;
    }
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE out = INVALID_HANDLE_VALUE;
    if (log) {   /* a window program has no console: its error text goes to the log, read when it stops with an error */
        out = CreateFileW(log, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (out != INVALID_HANDLE_VALUE) {
            SYSTEMTIME t;
            char head[96];
            GetLocalTime(&t);
            DWORD n = (DWORD)snprintf(head, sizeof head, "\r\n== %04u-%02u-%02u %02u:%02u ==\r\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
            WriteFile(out, head, n, &n, NULL);
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdOutput = out;
            si.hStdError = out;
            si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        }
    }
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, TRUE, hidden ? CREATE_NO_WINDOW : 0, NULL, root, &si, &pi)) {
        if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
        problem(L"Could not start Python.", 0);
        return 1;
    }
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    if (code && log) {
        wchar_t msg[MAX_PATH + 128];
        swprintf(msg, MAX_PATH + 128, L"%ls stopped with an error.\n\nWhat it said is in:\n%ls", NAME, log);
        problem(msg, 0);
    }
    return (int)code;
}

static int run(void) {
    if (!GetModuleFileNameW(NULL, root, MAX_PATH)) return 1;
    wchar_t *slash = wcsrchr(root, L'\\');
    if (slash) *slash = 0;
    static wchar_t cmd[BIG];
    const wchar_t *args = rest_of_command_line();
#ifdef TARGET_REPOS
    wchar_t script[MAX_PATH];
    swprintf(script, MAX_PATH, L"%ls\\tools\\setup-repos.ps1", root);
    if (!file_exists(script)) { problem(L"tools\\setup-repos.ps1 is not beside this exe: keep it in the dc-halo folder.", 0); return 1; }
    swprintf(cmd, BIG, L"powershell -NoProfile -ExecutionPolicy Bypass -File \"%ls\" %ls", script, args);
    return start(cmd, 0, NULL);
#else
    wchar_t check[MAX_PATH], python[MAX_PATH];
    swprintf(check, MAX_PATH, L"%ls\\launcher\\launcher.py", root);
    if (!file_exists(check)) { problem(L"launcher\\launcher.py is not beside this exe: keep it in the dc-halo folder.", 0); return 1; }
    if (!find_python(python)) {
        problem(L"Python 3.12 or newer was not found. Install it from python.org (tick \"Add python.exe to PATH\"), then start this again.", 1);
        return 9;
    }
    if (dryrun()) wprintf(L"python: %ls\n", python);
#ifndef STUB_CONSOLE
    if (!has_packages(python)) { problem(NEEDS_TEXT, 0); return 1; }
#endif
#ifdef TARGET_LAUNCHER
    const wchar_t *what = L"\"%ls\\launcher\\launcher.py\"";
#else
    const wchar_t *what = L"-m tools.mapeditor";
#endif
    wchar_t target[MAX_PATH + 32];
    swprintf(target, MAX_PATH + 32, what, root);
#ifdef STUB_CONSOLE
    swprintf(cmd, BIG, L"\"%ls\" %ls %ls", python, target, args);
    return start(cmd, 0, NULL);
#else
    /* pythonw.exe beside the python.exe that answered: no console window; without one, python.exe with no window */
    wchar_t pythonw[MAX_PATH], logdir[MAX_PATH], log[MAX_PATH];
    wcscpy(pythonw, python);
    wchar_t *base = wcsrchr(pythonw, L'\\');
    if (base) wcscpy(base + 1, L"pythonw.exe");
    if (!base || !file_exists(pythonw)) wcscpy(pythonw, python);
    swprintf(cmd, BIG, L"\"%ls\" %ls %ls", pythonw, target, args);
    /* the log folder rule of the launcher (FLYCAST_LOG_DIR default): dc-halo-logs beside the repo folder */
    wcscpy(logdir, root);
    wchar_t *up = wcsrchr(logdir, L'\\');
    if (up) *up = 0;
    wcsncat(logdir, L"\\dc-halo-logs", MAX_PATH - wcslen(logdir) - 1);
    CreateDirectoryW(logdir, NULL);
    swprintf(log, MAX_PATH, L"%ls\\%ls", logdir, LOG_NAME);
    return start(cmd, 1, dryrun() ? NULL : log);
#endif
#endif
}

#ifdef STUB_CONSOLE
int wmain(void) {
    int code = run();
    pause_if_own_console(code);
    return code;
}
#else
int WINAPI wWinMain(HINSTANCE a, HINSTANCE b, LPWSTR c, int d) {
    (void)a; (void)b; (void)c; (void)d;
    return run();
}
#endif
