/* cheater-init: PID 1 for Cheater OS.
 *
 * It establishes the console file descriptors, prints the boot banner and
 * supervises the Cheater Shell.  It is deliberately small: PID 1 must not
 * depend on a dynamic loader, libSystem or a fully populated filesystem.
 */
#include <cheater/syscall.h>
#include <cheater/string.h>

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
    }

    print(banner);
    print_pid("cheater-init: PID ");
    print("cheater-init: starting /usr/bin/velocityd (Velocity desktop)\n");

    /* Start the graphical desktop in the background before the serial shell.
     * The compositor owns /dev/fb0 and /dev/input0; the serial shell stays
     * available on /dev/console as a fallback. */
    int desktop_pid = cheater_fork();
    if (desktop_pid == 0) {
        char *desk_argv[] = { "/usr/bin/velocityd", CHEATER_NULL };
        cheater_execve(desk_argv[0], desk_argv, envp);
        print("cheater-init: exec /usr/bin/velocityd failed\n");
        cheater_exit(127);
    }
    if (desktop_pid < 0) {
        print("cheater-init: unable to fork Velocity desktop; continuing\n");
    }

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
            /* No fork support: execute the shell in PID 1 directly. */
            char *shell_argv[] = { "/bin/csh-cheater", CHEATER_NULL };
            cheater_execve(shell_argv[0], shell_argv, envp);
            print("cheater-init: unable to start shell\n");
            for (;;) { }
        }

        int status = 0;
        cheater_wait4(pid, &status, 0, CHEATER_NULL);
        print("cheater-init: shell exited, restarting\n");
    }
}
