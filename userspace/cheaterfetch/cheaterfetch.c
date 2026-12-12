/* cheaterfetch: small system information utility for Cheater OS. */
#include <cheater/syscall.h>
#include <cheater/string.h>

static void out(const char *s)
{
    cheater_write(1, s, cheater_strlen(s));
}

static void out_num(long v)
{
    char buf[32];
    out(cheater_itoa(v, buf, 10));
}

static void show_file(const char *path)
{
    int fd = cheater_open(path, CHEATER_O_RDONLY, 0);
    if (fd < 0) return;
    char buf[512];
    long n;
    while ((n = cheater_read(fd, buf, sizeof(buf))) > 0) {
        cheater_write(1, buf, (cheater_size_t)n);
    }
    cheater_close(fd);
}

static void field(const char *label, const char *value)
{
    out("  \033[38;5;208m");
    out(label);
    out("\033[0m ");
    out(value);
    out("\n");
}

int main(long argc, char **argv, char **envp)
{
    (void)argc; (void)argv; (void)envp;

    out("\n");
    out("  \033[38;5;208m/\\_/\\\\\033[0m      \033[1mCheater OS\033[0m 0.1.0\n");
    out("  \033[38;5;208m( o.o )\033[0m     Engineered for Speed.\n");
    out("  \033[38;5;208m > ^ <\033[0m\n");
    out("\n");

    char num[32];
    field("Kernel", "XNU 8020.140.41 (Mach + BSD + I/O Kit)");
    field("Arch", "x86_64");
    field("Boot", "UEFI");
    field("Exec", "Mach-O");
    field("PID", cheater_itoa(cheater_getpid(), num, 10));
    out("  \033[38;5;208mUID\033[0m ");
    out_num(cheater_getuid());
    out("  \033[38;5;208mGID\033[0m ");
    out_num(cheater_getgid());
    out("\n\n");

    out("  \033[2mRelease:\033[0m ");
    show_file("/etc/cheater-release");
    out("\n");
    return 0;
}
