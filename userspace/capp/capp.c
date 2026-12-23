/* capp: inspect, validate and run Cheater application bundles (.capp).
 *
 * A .capp bundle is a directory containing an Info.capp manifest and a
 * static Mach-O executable under Contents/MacOS. This utility uses only raw
 * XNU syscalls via libcheater, so it works before dyld/libSystem exist.
 *
 *   capp list
 *   capp info <bundle|name>
 *   capp check <bundle|name>
 *   capp run <bundle|name> [args...]
 */
#include <cheater/syscall.h>
#include <cheater/string.h>

#define PATH_MAX_C 512
#define MANIFEST_MAX 4096

struct capp_meta {
    char name[128];
    char identifier[128];
    char version[64];
    char executable[256];
    char icon[256];
    char description[256];
};

static void out(const char *s)
{
    cheater_write(1, s, cheater_strlen(s));
}

static void err(const char *s)
{
    cheater_write(2, s, cheater_strlen(s));
}

static void append(char *dst, unsigned long cap, const char *src)
{
    unsigned long n = cheater_strlen(dst);
    if (n < cap) {
        cheater_strncpy(dst + n, src, cap - n);
        dst[cap - 1] = '\0';
    }
}

static void join(char *dst, unsigned long cap, const char *a, const char *b)
{
    dst[0] = '\0';
    append(dst, cap, a);
    append(dst, cap, "/");
    append(dst, cap, b);
}

static int ends_with(const char *s, const char *suffix)
{
    unsigned long n = cheater_strlen(s);
    unsigned long m = cheater_strlen(suffix);
    return n >= m && cheater_strcmp(s + n - m, suffix) == 0;
}

static int contains_dotdot(const char *s)
{
    for (; *s; s++) {
        if (s[0] == '.' && s[1] == '.' &&
            (s[2] == '\0' || s[2] == '/')) {
            return 1;
        }
    }
    return 0;
}

/* Resolve a command-line bundle argument (absolute/relative path or name in
 * /Applications) into a normalized bundle path. */
static int resolve_bundle(const char *arg, char *dst, unsigned long cap)
{
    if (cheater_strchr(arg, '/')) {
        unsigned long n = cheater_strlen(arg);
        if (n + 1 > cap) {
            return -1;
        }
        cheater_strncpy(dst, arg, cap);
        return 0;
    }
    if (ends_with(arg, ".capp")) {
        join(dst, cap, "/Applications", arg);
    } else {
        char name[256];
        name[0] = '\0';
        append(name, sizeof(name), arg);
        append(name, sizeof(name), ".capp");
        join(dst, cap, "/Applications", name);
    }
    return 0;
}

static void trim_line(char *line)
{
    unsigned long n = cheater_strlen(line);
    while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r' ||
                     line[n - 1] == ' ' || line[n - 1] == '\t')) {
        line[--n] = '\0';
    }
}

static int read_manifest(const char *bundle, struct capp_meta *m)
{
    char path[PATH_MAX_C];
    char buf[MANIFEST_MAX];
    int fd;
    long total = 0;
    int saw_magic = 0;
    int have_exec = 0;

    cheater_memset(m, 0, sizeof(*m));
    join(path, sizeof(path), bundle, "Info.capp");
    fd = cheater_open(path, CHEATER_O_RDONLY, 0);
    if (fd < 0) {
        return -1;
    }
    while (total < (long)sizeof(buf) - 1) {
        long n = cheater_read(fd, buf + total, sizeof(buf) - 1 - (unsigned long)total);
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
        trim_line(line);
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
        if (cheater_strcmp(line, "name") == 0) {
            cheater_strncpy(m->name, eq, sizeof(m->name));
        } else if (cheater_strcmp(line, "identifier") == 0) {
            cheater_strncpy(m->identifier, eq, sizeof(m->identifier));
        } else if (cheater_strcmp(line, "version") == 0) {
            cheater_strncpy(m->version, eq, sizeof(m->version));
        } else if (cheater_strcmp(line, "executable") == 0) {
            cheater_strncpy(m->executable, eq, sizeof(m->executable));
            have_exec = 1;
        } else if (cheater_strcmp(line, "icon") == 0) {
            cheater_strncpy(m->icon, eq, sizeof(m->icon));
        } else if (cheater_strcmp(line, "description") == 0) {
            cheater_strncpy(m->description, eq, sizeof(m->description));
        } else {
            return -1;
        }
    }
    if (!saw_magic || !have_exec || m->name[0] == '\0' ||
        m->identifier[0] == '\0' || m->version[0] == '\0') {
        return -1;
    }
    if (cheater_strncmp(m->executable, "Contents/MacOS/", 15) != 0 ||
        cheater_strlen(m->executable) <= 15 || contains_dotdot(m->executable)) {
        return -1;
    }
    if (m->icon[0] != '\0') {
        if (cheater_strncmp(m->icon, "Contents/Resources/", 19) != 0 ||
            contains_dotdot(m->icon) || !ends_with(m->icon, ".cri")) {
            return -1;
        }
    }
    return 0;
}

static unsigned long read_u32le(const unsigned char *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static int bad_load_command(unsigned long cmd)
{
    switch (cmd) {
    case 0x0c: return 1;          /* LC_LOAD_DYLIB */
    case 0x0d: return 1;          /* LC_ID_DYLIB */
    case 0x0e: return 1;          /* LC_LOAD_DYLINKER */
    case 0x0f: return 1;          /* LC_ID_DYLINKER */
    case 0x20: return 1;          /* LC_LAZY_LOAD_DYLIB */
    case 0x22: return 1;          /* LC_DYLD_INFO */
    case 0x80000018UL: return 1;  /* LC_LOAD_WEAK_DYLIB */
    case 0x8000001fUL: return 1;  /* LC_REEXPORT_DYLIB */
    case 0x80000022UL: return 1;  /* LC_DYLD_INFO_ONLY */
    case 0x80000023UL: return 1;  /* LC_LOAD_UPWARD_DYLIB */
    case 0x80000033UL: return 1;  /* LC_DYLD_EXPORTS_TRIE */
    case 0x80000034UL: return 1;  /* LC_DYLD_CHAINED_FIXUPS */
    default: return 0;
    }
}

/* Validate the 64-bit x86_64 MH_EXECUTE header and load commands. */
static int check_macho(const char *path)
{
    unsigned char hdr[32];
    unsigned char cmds[32768];
    int fd = cheater_open(path, CHEATER_O_RDONLY, 0);
    long n;
    unsigned long ncmds, sizeofcmds, off, i;
    int entry = 0;

    if (fd < 0) {
        return -1;
    }
    n = cheater_read(fd, hdr, sizeof(hdr));
    if (n != (long)sizeof(hdr)) {
        cheater_close(fd);
        return -1;
    }
    if (read_u32le(hdr) != 0xfeedfacfUL ||
        read_u32le(hdr + 4) != 0x01000007UL ||
        read_u32le(hdr + 12) != 2UL) {
        cheater_close(fd);
        return -1;
    }
    ncmds = read_u32le(hdr + 16);
    sizeofcmds = read_u32le(hdr + 20);
    if (sizeofcmds > sizeof(cmds) || ncmds > 512) {
        cheater_close(fd);
        return -1;
    }
    n = cheater_read(fd, cmds, sizeofcmds);
    cheater_close(fd);
    if (n != (long)sizeofcmds) {
        return -1;
    }
    off = 0;
    for (i = 0; i < ncmds; i++) {
        unsigned long cmd, cmdsize;
        if (off + 8 > sizeofcmds) {
            return -1;
        }
        cmd = read_u32le(cmds + off);
        cmdsize = read_u32le(cmds + off + 4);
        if (cmdsize < 8 || off + cmdsize > sizeofcmds) {
            return -1;
        }
        if (bad_load_command(cmd)) {
            return -1;
        }
        if (cmd == 0x5 || cmd == 0x80000028UL) {
            entry = 1;
        }
        off += cmdsize;
    }
    if (off != sizeofcmds || !entry) {
        return -1;
    }
    return 0;
}

static int check_icon(const char *bundle, const char *icon)
{
    char path[PATH_MAX_C];
    unsigned char hdr[16];
    int fd;
    long n;
    unsigned long w, h;

    join(path, sizeof(path), bundle, icon);
    fd = cheater_open(path, CHEATER_O_RDONLY, 0);
    if (fd < 0) {
        return -1;
    }
    n = cheater_read(fd, hdr, sizeof(hdr));
    cheater_close(fd);
    if (n != (long)sizeof(hdr)) {
        return -1;
    }
    if (hdr[0] != 'C' || hdr[1] != 'R' || hdr[2] != 'I' || hdr[3] != '1') {
        return -1;
    }
    w = read_u32le(hdr + 4);
    h = read_u32le(hdr + 8);
    if (w == 0 || h == 0) {
        return -1;
    }
    return 0;
}

static int load_bundle(const char *arg, char *bundle, unsigned long cap,
                       struct capp_meta *m, char *exe, unsigned long execap)
{
    if (resolve_bundle(arg, bundle, cap) < 0) {
        return -1;
    }
    if (!ends_with(bundle, ".capp")) {
        return -1;
    }
    if (read_manifest(bundle, m) < 0) {
        return -1;
    }
    join(exe, execap, bundle, m->executable);
    return 0;
}

static int cmd_list(void)
{
    int fd = cheater_open("/Applications", CHEATER_O_RDONLY, 0);
    char buf[4096];
    cheater_off_t base = 0;
    int any = 0;

    if (fd < 0) {
        out("capp: /Applications is not available\n");
        return 1;
    }
    out("Applications in /Applications:\n");
    for (;;) {
        long n = cheater_getdirentries64(fd, buf, sizeof(buf), &base);
        long off = 0;
        if (n <= 0) {
            break;
        }
        while (off < n) {
            struct cheater_dirent64 *d = (struct cheater_dirent64 *)(buf + off);
            if (d->d_reclen == 0) {
                break;
            }
            if (ends_with(d->d_name, ".capp")) {
                out("  ");
                out(d->d_name);
                out("\n");
                any = 1;
            }
            off += d->d_reclen;
        }
    }
    cheater_close(fd);
    if (!any) {
        out("  (none)\n");
    }
    return 0;
}

static int cmd_info_or_check(const char *arg, int check)
{
    char bundle[PATH_MAX_C];
    char exe[PATH_MAX_C];
    struct capp_meta m;

    if (load_bundle(arg, bundle, sizeof(bundle), &m, exe, sizeof(exe)) < 0) {
        err("capp: invalid bundle or manifest: ");
        err(arg);
        err("\n");
        return 1;
    }
    if (check) {
        if (check_macho(exe) < 0) {
            err("capp: executable is missing or not a static x86_64 Mach-O: ");
            err(exe);
            err("\n");
            return 1;
        }
        if (m.icon[0] != '\0' && check_icon(bundle, m.icon) < 0) {
            err("capp: icon is missing or not a CRI1 image\n");
            return 1;
        }
        out("OK ");
        out(bundle);
        out(": ");
        out(m.name);
        out(" ");
        out(m.version);
        out(" static x86_64 Mach-O\n");
        return 0;
    }
    out("name: "); out(m.name); out("\n");
    out("identifier: "); out(m.identifier); out("\n");
    out("version: "); out(m.version); out("\n");
    out("executable: "); out(m.executable); out("\n");
    if (m.icon[0] != '\0') {
        out("icon: "); out(m.icon); out("\n");
    }
    if (m.description[0] != '\0') {
        out("description: "); out(m.description); out("\n");
    }
    return 0;
}

static int cmd_run(const char *arg, char **argv, long argc, char **envp)
{
    char bundle[PATH_MAX_C];
    char exe[PATH_MAX_C];
    struct capp_meta m;
    char *run_argv[32];
    long i, n = 0;

    if (load_bundle(arg, bundle, sizeof(bundle), &m, exe, sizeof(exe)) < 0) {
        err("capp: invalid bundle or manifest: ");
        err(arg);
        err("\n");
        return 1;
    }
    if (check_macho(exe) < 0) {
        err("capp: executable is missing or not a static x86_64 Mach-O\n");
        return 1;
    }
    run_argv[n++] = exe;
    for (i = 3; i < argc && n < 31; i++) {
        run_argv[n++] = argv[i];
    }
    run_argv[n] = CHEATER_NULL;
    cheater_execve(exe, run_argv, envp);
    err("capp: exec failed: ");
    err(exe);
    err("\n");
    return 126;
}

int main(long argc, char **argv, char **envp)
{
    if (argc < 2) {
        out("usage: capp list\n"
            "       capp info <bundle.capp|name>\n"
            "       capp check <bundle.capp|name>\n"
            "       capp run <bundle.capp|name> [args...]\n");
        return 2;
    }
    if (cheater_strcmp(argv[1], "list") == 0) {
        return cmd_list();
    }
    if (cheater_strcmp(argv[1], "info") == 0) {
        return argc > 2 ? cmd_info_or_check(argv[2], 0) : 2;
    }
    if (cheater_strcmp(argv[1], "check") == 0) {
        return argc > 2 ? cmd_info_or_check(argv[2], 1) : 2;
    }
    if (cheater_strcmp(argv[1], "run") == 0) {
        return argc > 2 ? cmd_run(argv[2], argv, argc, envp) : 2;
    }
    err("capp: unknown command: ");
    err(argv[1]);
    err("\n");
    return 2;
}
