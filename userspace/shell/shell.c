/* csh-cheater: the Cheater Shell.
 *
 * A deliberately dependency-free Mach-O userland program.  It speaks only
 * raw XNU BSD syscalls, so it can run before libSystem or dyld exist.
 */
#include <cheater/syscall.h>
#include <cheater/string.h>

#define LINE_MAX 512
#define ARG_MAX  32

static char cwd[512] = "/";
static char *saved_envp[1] = { CHEATER_NULL };

static void out(const char *s)
{
    cheater_write(1, s, cheater_strlen(s));
}

static void out_num(long v)
{
    char buf[32];
    out(cheater_itoa(v, buf, 10));
}

static void prompt(void)
{
    out("cheater:");
    out(cwd);
    out("$ ");
}

static int read_line(char *buf, int cap)
{
    int len = 0;
    for (;;) {
        char c;
        long n = cheater_read(0, &c, 1);
        if (n <= 0) {
            return -1;
        }
        if (c == '\r' || c == '\n') {
            out("\n");
            buf[len] = '\0';
            return len;
        }
        if (c == 0x7f || c == '\b') {
            if (len > 0) {
                len--;
            }
            continue;
        }
        if (c == 0x03) { /* Ctrl-C */
            out("^C\n");
            len = 0;
            buf[0] = '\0';
            return 0;
        }
        if (len + 1 < cap) {
            buf[len++] = c;
        }
    }
}

static int split(char *line, char **argv, int max)
{
    int argc = 0;
    char *p = line;
    while (*p && argc < max - 1) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        argv[argc++] = p;
        while (*p && *p != ' ' && *p != '\t') p++;
        if (*p) *p++ = '\0';
    }
    argv[argc] = CHEATER_NULL;
    return argc;
}

static void path_join(const char *base, const char *rel, char *dst, unsigned long cap)
{
    char tmp[1024];
    unsigned long n = 0;

    if (rel[0] == '/') {
        cheater_strncpy(tmp, rel, sizeof(tmp));
    } else {
        cheater_strncpy(tmp, base, sizeof(tmp) - 1);
        n = cheater_strlen(tmp);
        if (n == 0 || tmp[n - 1] != '/') {
            tmp[n++] = '/';
        }
        cheater_strncpy(tmp + n, rel, sizeof(tmp) - n - 1);
    }

    /* Normalize . and .. components. */
    char *parts[64];
    int count = 0;
    char *p = tmp;
    int absolute = (*p == '/');
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        char *start = p;
        while (*p && *p != '/') p++;
        if (*p) *p++ = '\0';
        if (cheater_strcmp(start, ".") == 0) continue;
        if (cheater_strcmp(start, "..") == 0) {
            if (count > 0) count--;
            continue;
        }
        if (count < 63) parts[count++] = start;
    }

    unsigned long off = 0;
    if (absolute && off + 1 < cap) dst[off++] = '/';
    for (int i = 0; i < count; i++) {
        unsigned long len = cheater_strlen(parts[i]);
        if (off + len + 2 >= cap) break;
        cheater_memcpy(dst + off, parts[i], len);
        off += len;
        if (i + 1 < count) dst[off++] = '/';
    }
    if (off == 0) dst[off++] = '/';
    dst[off] = '\0';
}

static void dirname_of(const char *path, char *dst, unsigned long cap)
{
    unsigned long n = cheater_strlen(path);
    if (n == 0) { cheater_strncpy(dst, "/", cap); return; }
    while (n > 1 && path[n - 1] == '/') n--;
    while (n > 1 && path[n - 1] != '/') n--;
    if (n > 1) n--;
    if (n == 0) n = 1;
    if (n >= cap) n = cap - 1;
    cheater_memcpy(dst, path, n);
    dst[n] = '\0';
}

static int cmd_cd(int argc, char **argv)
{
    char next[512];
    const char *target = argc > 1 ? argv[1] : "/";
    path_join(cwd, target, next, sizeof(next));
    if (cheater_chdir(next) < 0) {
        out("cd: cannot enter ");
        out(next);
        out("\n");
        return 1;
    }
    cheater_strncpy(cwd, next, sizeof(cwd));
    return 0;
}

static int cmd_ls(int argc, char **argv)
{
    char path[512];
    if (argc > 1) path_join(cwd, argv[1], path, sizeof(path));
    else cheater_strncpy(path, cwd, sizeof(path));

    int fd = cheater_open(path, CHEATER_O_RDONLY, 0);
    if (fd < 0) {
        out("ls: cannot open ");
        out(path);
        out("\n");
        return 1;
    }

    char buf[4096];
    cheater_off_t base = 0;
    for (;;) {
        long n = cheater_getdirentries64(fd, buf, sizeof(buf), &base);
        if (n <= 0) break;
        long off = 0;
        while (off < n) {
            struct cheater_dirent64 *d = (struct cheater_dirent64 *)(buf + off);
            if (d->d_reclen == 0) break;
            const char *name = d->d_name;
            if (!(name[0] == '.' && name[1] == '\0') &&
                !(name[0] == '.' && name[1] == '.' && name[2] == '\0')) {
                out(name);
                if (d->d_type == CHEATER_DT_DIR) out("/");
                out("  ");
            }
            off += d->d_reclen;
        }
    }
    out("\n");
    cheater_close(fd);
    return 0;
}

static int cmd_cat(int argc, char **argv)
{
    if (argc < 2) {
        out("usage: cat FILE...\n");
        return 1;
    }
    int rc = 0;
    for (int i = 1; i < argc; i++) {
        char path[512];
        path_join(cwd, argv[i], path, sizeof(path));
        int fd = cheater_open(path, CHEATER_O_RDONLY, 0);
        if (fd < 0) {
            out("cat: ");
            out(path);
            out(": not found\n");
            rc = 1;
            continue;
        }
        char buf[512];
        long n;
        while ((n = cheater_read(fd, buf, sizeof(buf))) > 0) {
            cheater_write(1, buf, (cheater_size_t)n);
        }
        cheater_close(fd);
    }
    return rc;
}

static int cmd_echo(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        if (i > 1) out(" ");
        out(argv[i]);
    }
    out("\n");
    return 0;
}

static int cmd_help(void)
{
    out("Cheater Shell built-ins:\n"
        "  help                 show this help\n"
        "  echo ARG...          print arguments\n"
        "  pwd                  print working directory\n"
        "  cd [DIR]             change directory\n"
        "  ls [DIR]             list directory\n"
        "  cat FILE...          print files\n"
        "  uname                print system identity\n"
        "  cheaterfetch         show system information\n"
        "  clear                clear the terminal\n"
        "  reboot | poweroff    restart or power off\n"
        "  exit                 leave the shell\n"
        "  APP.capp | /path/APP.capp   run a Cheater application bundle\n"
        "  APP                  run /Applications/APP.capp if present\n"
        "Any other command is executed from /bin or /usr/bin.\n");
    return 0;
}

static int cmd_uname(void)
{
    out("Cheater OS 0.1.0 cheater x86_64 XNU 8020.140.41\n");
    return 0;
}

static int run_program(const char *path, char **argv)
{
    int pid = cheater_fork();
    if (pid == 0) {
        cheater_execve(path, argv, saved_envp);
        out("csh: exec failed\n");
        cheater_exit(126);
    }
    if (pid < 0) {
        out("csh: fork failed\n");
        return 1;
    }
    int status = 0;
    cheater_wait4(pid, &status, 0, CHEATER_NULL);
    return status;
}

/* Read the executable key from <bundle>/Info.capp. Returns 0 only for a
 * manifest with CAPPMAGIC=1 and a safe Contents/MacOS/<name> path. */
static int capp_executable(const char *bundle, char *rel, unsigned long cap)
{
    char path[640];
    char buf[2048];
    long total = 0;
    int fd;
    int saw_magic = 0;
    int found = 0;

    path_join(bundle, "Info.capp", path, sizeof(path));
    fd = cheater_open(path, CHEATER_O_RDONLY, 0);
    if (fd < 0) {
        return -1;
    }
    while (total < (long)sizeof(buf) - 1) {
        long n = cheater_read(fd, buf + total,
                              sizeof(buf) - 1 - (unsigned long)total);
        if (n <= 0) {
            break;
        }
        total += n;
    }
    cheater_close(fd);
    if (total <= 0) {
        return -1;
    }
    buf[total] = '\0';

    char *p = buf;
    while (*p) {
        char *line = p;
        char *eq;
        while (*p && *p != '\n') {
            p++;
        }
        if (*p == '\n') {
            *p++ = '\0';
        }
        unsigned long len = cheater_strlen(line);
        while (len > 0 && (line[len - 1] == '\r' ||
                           line[len - 1] == ' ' || line[len - 1] == '\t')) {
            line[--len] = '\0';
        }
        while (*line == ' ' || *line == '\t') {
            line++;
        }
        if (*line == '\0' || *line == '#') {
            continue;
        }
        if (cheater_strcmp(line, "CAPPMAGIC=1") == 0) {
            saw_magic = 1;
            continue;
        }
        if (!saw_magic) {
            return -1;
        }
        eq = cheater_strchr(line, '=');
        if (!eq) {
            return -1;
        }
        *eq++ = '\0';
        if (cheater_strcmp(line, "executable") == 0) {
            cheater_strncpy(rel, eq, cap);
            found = 1;
        }
    }
    if (!saw_magic || !found) {
        return -1;
    }
    if (cheater_strncmp(rel, "Contents/MacOS/", 15) != 0 ||
        cheater_strlen(rel) <= 15) {
        return -1;
    }
    if (cheater_strchr(rel, '\n') != CHEATER_NULL) {
        return -1;
    }
    for (char *q = rel; *q; q++) {
        if (q[0] == '.' && q[1] == '.' &&
            (q[2] == '\0' || q[2] == '/')) {
            return -1;
        }
    }
    return 0;
}

static int run_capp(const char *bundle, char **argv)
{
    char rel[256];
    char exe[640];

    if (capp_executable(bundle, rel, sizeof(rel)) < 0) {
        return -1;
    }
    path_join(bundle, rel, exe, sizeof(exe));
    return run_program(exe, argv);
}

static int run_external(int argc, char **argv)
{
    char path[640];
    char bundle[640];
    unsigned long n = cheater_strlen(argv[0]);

    (void)argc;
    /* Explicit bundle path (relative to the shell's cwd or absolute). */
    if (n >= 5 && cheater_strcmp(argv[0] + n - 5, ".capp") == 0) {
        path_join(cwd, argv[0], bundle, sizeof(bundle));
        if (run_capp(bundle, argv) < 0) {
            out("csh: invalid .capp bundle: ");
            out(bundle);
            out("\n");
            return 126;
        }
        return 0;
    }
    /* Bare app name: look for /Applications/<name>.capp first. */
    if (cheater_strchr(argv[0], '/') == CHEATER_NULL && n < 200) {
        cheater_strncpy(bundle, "/Applications/", sizeof(bundle));
        cheater_strcat(bundle, argv[0]);
        cheater_strcat(bundle, ".capp");
        if (run_capp(bundle, argv) >= 0) {
            return 0;
        }
    }

    path_join("/bin", argv[0], path, sizeof(path));
    int probe = cheater_open(path, CHEATER_O_RDONLY, 0);
    if (probe < 0) {
        path_join("/usr/bin", argv[0], path, sizeof(path));
        probe = cheater_open(path, CHEATER_O_RDONLY, 0);
        if (probe < 0) {
            out("csh: command not found: ");
            out(argv[0]);
            out("\n");
            return 127;
        }
    }
    cheater_close(probe);
    return run_program(path, argv);
}

int main(long argc, char **argv, char **envp)
{
    (void)argc;
    (void)argv;
    saved_envp[0] = CHEATER_NULL;
    (void)envp;

    out("\nCheater Shell 0.1.0 - type 'help' for commands\n\n");

    char line[LINE_MAX];
    char *args[ARG_MAX];

    for (;;) {
        prompt();
        int n = read_line(line, sizeof(line));
        if (n < 0) {
            out("\n");
            return 0;
        }
        int ac = split(line, args, ARG_MAX);
        if (ac == 0) continue;

        if (cheater_strcmp(args[0], "exit") == 0) {
            return 0;
        } else if (cheater_strcmp(args[0], "help") == 0) {
            cmd_help();
        } else if (cheater_strcmp(args[0], "echo") == 0) {
            cmd_echo(ac, args);
        } else if (cheater_strcmp(args[0], "pwd") == 0) {
            out(cwd);
            out("\n");
        } else if (cheater_strcmp(args[0], "cd") == 0) {
            cmd_cd(ac, args);
        } else if (cheater_strcmp(args[0], "ls") == 0) {
            cmd_ls(ac, args);
        } else if (cheater_strcmp(args[0], "cat") == 0) {
            cmd_cat(ac, args);
        } else if (cheater_strcmp(args[0], "uname") == 0) {
            cmd_uname();
        } else if (cheater_strcmp(args[0], "clear") == 0) {
            out("\033[2J\033[H");
        } else if (cheater_strcmp(args[0], "reboot") == 0) {
            out("rebooting...\n");
            cheater_reboot(CHEATER_RB_AUTOBOOT);
            out("reboot failed\n");
        } else if (cheater_strcmp(args[0], "poweroff") == 0) {
            out("powering off...\n");
            cheater_reboot(CHEATER_RB_POWEROFF);
            out("poweroff failed\n");
        } else {
            run_external(ac, args);
        }
    }
}
