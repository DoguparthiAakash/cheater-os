/* hello: demo application bundled as Hello.capp for Cheater OS.
 *
 * It is a freestanding static Mach-O executable that only uses libcheater's
 * raw XNU syscall wrappers, so it runs without a dynamic linker or libSystem.
 */
#include <cheater/syscall.h>
#include <cheater/string.h>

static void out(const char *s)
{
    cheater_write(1, s, cheater_strlen(s));
}

int main(long argc, char **argv, char **envp)
{
    (void)envp;
    out("Hello from a Cheater .capp bundle!\n");
    out("App: Hello 1.0.0 (os.cheater.hello)\n");
    out("Runtime: freestanding static Mach-O x86_64\n");
    if (argc > 1) {
        out("Arguments:");
        for (long i = 1; i < argc; i++) {
            out(" ");
            out(argv[i]);
        }
        out("\n");
    }
    out("Engineered for Speed.\n");
    return 0;
}
