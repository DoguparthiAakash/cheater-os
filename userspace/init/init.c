/* cheater-init: PID 1 for Cheater OS.
 *
 * It establishes the console file descriptors, prints the boot banner and
 * supervises the Cheater Shell.  It is deliberately small: PID 1 must not
 * depend on a dynamic loader, libSystem or a fully populated filesystem.
 */
#include <cheater/syscall.h>
#include <cheater/string.h>

int cheater_shell_main(long argc, char **argv, char **envp);
static void print(const char *s);

/* select(2) with no descriptors is a bounded delay when the console is
 * unavailable or has reached EOF; never terminate PID 1 or spin at full CPU. */
static void pause_retry(void)
{
    struct { long sec; int usec; int padding; } timeout = {1, 0, 0};
    cheater_syscall5(93, 0, 0, 0, 0, (long)&timeout);
}

static void rescue_shell(char **envp)
{
    char *args[] = { "rescue-shell", CHEATER_NULL };
    print("cheater-init: embedded rescue shell (mockfs root)\n");
    if (cheater_getpid() == 1) print("CHEATER_PID1_READY\n");
    for (;;) {
        cheater_shell_main(1, args, envp);
        pause_retry();
    }
}

static const char banner[] =
    "\n"
    "  Cheater OS 0.1.0 (xnu-8020.140.41)\n"
    "  Engineered for Speed.\n"
    "\n";

static void print(const char *s)
{
    cheater_write(1, s, cheater_strlen(s));
}

static void print_pid(const char *prefix)
{
    char num[24];
    print(prefix);
    print(cheater_itoa(cheater_getpid(), num, 10));
    print("\n");
}

int main(long argc, char **argv, char **envp)
{
    (void)argc;
    (void)argv;

    int con = cheater_open("/dev/console", CHEATER_O_RDWR, 0);
    if (con >= 0) {
        cheater_dup2(con, 0);
        cheater_dup2(con, 1);
        cheater_dup2(con, 2);
        if (con > 2) cheater_close(con);
    }

    print(banner);
    print_pid("cheater-init: PID ");
    int shell = cheater_open("/bin/csh-cheater", CHEATER_O_RDONLY, 0);
    if (shell < 0) {
        rescue_shell(envp);
    }
    cheater_close(shell);
    print("cheater-init: starting /bin/csh-cheater\n");

    for (;;) {
        int pid = cheater_fork();
        if (pid == 0) {
            char *shell_argv[] = { "/bin/csh-cheater", CHEATER_NULL };
            cheater_execve(shell_argv[0], shell_argv, envp);
            print("cheater-init: exec /bin/csh-cheater failed\n");
            cheater_exit(127);
        }

        if (pid < 0) {
            rescue_shell(envp);
        }

        int status = 0;
        cheater_wait4(pid, &status, 0, CHEATER_NULL);
        print("cheater-init: shell exited, restarting\n");
    }
}
