/* Cheater OS C runtime entry point for static Mach-O binaries. */
    .text
    .globl _start
_start:
    movq    (%rsp), %rdi            /* argc */
    leaq    8(%rsp), %rsi           /* argv */
    leaq    16(%rsp,%rdi,8), %rdx   /* envp */
    andq    $-16, %rsp
    callq   _main
    movl    %eax, %edi
    movq    $0x2000001, %rax        /* SYS_exit */
    syscall
    hlt
