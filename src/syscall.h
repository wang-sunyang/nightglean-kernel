/* ============================================================
 *  nightglean kernel - System call interface
 *  Build 008: Process isolation + syscall argument validation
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

/* --- User address-space layout (Build 008 isolation) ---
 * Pages flagged U/S=1 (ring 3 may access), everything else U/S=0.
 * The user demo program is linked at 0x10000, its strings at 0x11000,
 * and its stack at 0x94000. */
#define USER_CODE_PAGE   0x10000u
#define USER_DATA_PAGE   0x11000u
#define USER_DATA_PAGE2  0x12000u
#define USER_STACK_BASE  0x93000u
#define USER_STACK_TOP   0x95000u

/* Validate that [ptr, ptr+len) lies entirely within user-accessible pages.
 * Returns 1 if valid, 0 if the pointer escapes into kernel space. */
int syscall_valid_user_range(unsigned int ptr, unsigned int len);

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

/* Build 009: switch to process idx's CR3 and iret into the ring3 program. */
void syscall_launch_process(int idx);

#endif
