/*
 * Minimal newlib support for the Makefile build (arm-none-eabi-gcc + nosys.specs).
 *
 * In MCUXpresso, the "newlib nohost" library provides _sbrk. With plain GCC we
 * provide it here, bounded by the heap region defined in lpc55s69_calc.ld.
 * File and console I/O (_open, _close, _read, _write) live in source/sysdep.c.
 */
#include <errno.h>
#include <stddef.h>

extern char _pvHeapStart;
extern char _pvHeapLimit;

void *_sbrk(ptrdiff_t incr)
{
    static char *heap_end = &_pvHeapStart;
    char *prev = heap_end;

    if (heap_end + incr > &_pvHeapLimit || heap_end + incr < &_pvHeapStart) {
        errno = ENOMEM;
        return (void *)-1;
    }
    heap_end += incr;
    return prev;
}
