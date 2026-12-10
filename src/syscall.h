/* ============================================================
 *  nightglean kernel - System call interface
 *  Build 007: Ring 3 user mode
 *
 *  User <-> kernel ABI:
 *    EAX = syscall number
 *    EBX = arg1
 *    ECX = arg2
 *    EDX = arg3
 *    int 0x80
 *    result returned in EAX
 * ============================================================ */
#ifndef NG_SYSCALL_H
#define NG_SYSCALL_H

/* Syscall numbers */
#define SYS_PRINT   0          /* EBX = char* str, ECX = length */
#define SYS_GETPID  1          /* returns current task id */
#define SYS_EXIT    2          /* EBX = exit code - do not return */

/* Install the int 0x80 gate in the IDT (must be called after idt_init). */
void syscall_init(void);

/* C dispatcher called from assembly syscall stub.
 * Returns the value placed in EAX on return to user mode. */
unsigned int syscall_dispatch(unsigned int num, unsigned int a,
                              unsigned int b, unsigned int c);

/* Register a print callback so sys_print can output without depending
 * on kernel.c internals. */
typedef void (*print_fn)(const char *, unsigned int);
void syscall_set_print(print_fn fn);

/* The user-mode demo entry (assembly, runs in ring 3). */
extern void user_program(void);

/* Launch the ring 3 demo. Never returns to the caller in the normal sense
 * (the user program eventually calls SYS_EXIT which jumps back to kernel). */
void syscall_launch_user(void);

#endif
