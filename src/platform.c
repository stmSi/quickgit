#include "platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
extern char **environ;
bool run_gh(char *args[], char *out, size_t cap) {
#ifdef __APPLE__
    const char *cli =
        access("/opt/homebrew/bin/gh", X_OK) == 0 ? "/opt/homebrew/bin/gh" : "/usr/local/bin/gh";
#else
    const char *cli = "gh";
#endif
    int p[2];
    if (pipe(p))
        return false;
    pid_t pid;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addclose(&actions, p[0]);
    posix_spawn_file_actions_adddup2(&actions, p[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&actions, p[1]);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    int rc = posix_spawnp(&pid, cli, &actions, NULL, args, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(p[1]);
    if (rc) {
        close(p[0]);
        return false;
    }
    size_t used = 0;
    ssize_t n;
    for (;;) {
        n = read(p[0], out + used, cap - used);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        used += n;
        if (used == cap)
            break;
    }
    close(p[0]);
    int st = 0;
    pid_t done;
    do {
        done = waitpid(pid, &st, 0);
    } while (done < 0 && errno == EINTR);
    if (n < 0 || used >= cap || done != pid || st || !used)
        return false;
    out[used] = 0;
    return true;
}
bool login_launch(const char *script) {
    pid_t pid;
#ifdef __APPLE__
    char *args[] = {"/usr/bin/open", (char *)script, NULL};
    if (posix_spawn(&pid, args[0], NULL, NULL, args, environ))
        return false;
    int st;
    return waitpid(pid, &st, 0) == pid && st == 0;
#else
    (void)script;
    const char *names[] = {"x-terminal-emulator", "gnome-terminal", "konsole", "xterm"};
    for (int i = 0; i < 4; i++) {
        char *args[] = {(char *)names[i],
                        i == 1 ? "--" : "-e",
                        "gh",
                        "auth",
                        "login",
                        "--hostname",
                        "github.com",
                        "--web",
                        "--git-protocol",
                        "https",
                        "--skip-ssh-key",
                        NULL};
        if (!posix_spawnp(&pid, names[i], NULL, NULL, args, environ))
            return true;
    }
    return false;
#endif
}
#else
#include <windows.h>
#include <shellapi.h>
static bool cli_path(char *path) {
    char dir[MAX_PATH];
    DWORD n = GetEnvironmentVariableA("ProgramFiles", dir, sizeof dir);
    if (n && n < sizeof dir) {
        snprintf(path, MAX_PATH, "%s\\GitHub CLI\\gh.exe", dir);
        if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES)
            return true;
    }
    n = SearchPathA(NULL, "gh.exe", NULL, MAX_PATH, path, NULL);
    return n && n < MAX_PATH;
}
// Use a fixed executable and a restricted argument alphabet, never cmd.exe.
bool run_gh(char *args[], char *out, size_t cap) {
    char exe[MAX_PATH], cmd[1024] = "gh";
    if (!cli_path(exe))
        return false;
    for (int i = 1; args[i]; i++) {
        if (strlen(cmd) + strlen(args[i]) + 2 > sizeof cmd ||
            strspn(args[i], "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") !=
                strlen(args[i]))
            return false;
        strcat(cmd, " ");
        strcat(cmd, args[i]);
    }
    SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
    HANDLE r, w;
    if (!CreatePipe(&r, &w, &sa, 0))
        return false;
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
    HANDLE null = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              &sa, OPEN_EXISTING, 0, NULL);
    STARTUPINFOA si = {.cb = sizeof(si),
                       .dwFlags = STARTF_USESTDHANDLES,
                       .hStdInput = null,
                       .hStdOutput = w,
                       .hStdError = null};
    PROCESS_INFORMATION pi = {0};
    BOOL ok = CreateProcessA(exe, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    CloseHandle(w);
    CloseHandle(null);
    if (!ok) {
        CloseHandle(r);
        return false;
    }
    DWORD got = 0, status = 1;
    size_t n = 0;
    while (n < cap && ReadFile(r, out + n, (DWORD)(cap - n), &got, NULL) && got)
        n += got;
    CloseHandle(r);
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &status);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (!n || n >= cap || status)
        return false;
    out[n] = 0;
    return true;
}
bool login_launch(const char *script) {
    (void)script;
    char exe[MAX_PATH];
    return cli_path(exe) &&
           (INT_PTR)ShellExecuteA(
               NULL, "open", exe,
               "auth login --hostname github.com --web --git-protocol https --skip-ssh-key", NULL,
               SW_SHOWNORMAL) > 32;
}
#endif

#if !defined(__APPLE__)
#ifdef _WIN32
void platform_read(const char *name, char *out, int cap) {
    DWORD n = cap;
    if (RegGetValueA(HKEY_CURRENT_USER, "Software\\QuickGit", name, RRF_RT_REG_SZ, NULL, out, &n) !=
        ERROR_SUCCESS)
        out[0] = 0;
}
void platform_write(const char *name, const char *value) {
    RegSetKeyValueA(HKEY_CURRENT_USER, "Software\\QuickGit", name, REG_SZ, value, strlen(value) + 1);
}
bool platform_dark(void) {
    DWORD light = 0, n = sizeof light;
    RegGetValueA(HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 "AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &light, &n);
    return !light;
}
#else
#include <sys/stat.h>
static FILE *preference(const char *name, const char *mode) {
    const char *home = getenv("HOME"), *config = getenv("XDG_CONFIG_HOME");
    if (!home)
        return NULL;
    char dir[2048], path[2100];
    if (config && *config)
        snprintf(dir, sizeof dir, "%s", config);
    else
        snprintf(dir, sizeof dir, "%s/.config", home);
    if (mode[0] == 'w')
        mkdir(dir, 0700);
    if (strlen(dir) + 10 > sizeof dir)
        return NULL;
    strcat(dir, "/quickgit");
    if (mode[0] == 'w')
        mkdir(dir, 0700);
    snprintf(path, sizeof path, "%s/%s", dir, name);
    return fopen(path, mode);
}
void platform_read(const char *name, char *out, int cap) {
    FILE *fp = preference(name, "r");
    out[0] = 0;
    if (fp) {
        if (fgets(out, cap, fp))
            out[strcspn(out, "\n")] = 0;
        fclose(fp);
    }
}
void platform_write(const char *name, const char *value) {
    FILE *fp = preference(name, "w");
    if (fp) {
        fputs(value, fp);
        fclose(fp);
    }
}
bool platform_dark(void) {
    const char *theme = getenv("GTK_THEME");
    if (theme)
        return strcasestr(theme, "dark") != NULL;
    FILE *fp = popen("gsettings get org.gnome.desktop.interface color-scheme 2>/dev/null", "r");
    if (!fp)
        return true;
    char buf[128] = {0};
    bool dark = !fgets(buf, sizeof buf, fp) || !strstr(buf, "light");
    pclose(fp);
    return dark;
}
#endif
#endif
