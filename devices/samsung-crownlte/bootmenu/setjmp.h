/* GCC freestanding setjmp support for unmodified zlib puff.c. */
#ifndef CROWN_BOOTMENU_SETJMP_H
#define CROWN_BOOTMENU_SETJMP_H
typedef void *jmp_buf[5];
#define setjmp(env) __builtin_setjmp(env)
#define longjmp(env, value) __builtin_longjmp(env, 1)
#endif
