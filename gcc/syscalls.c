/*
 * Minimal newlib support for the Makefile build (arm-none-eabi-gcc + nosys.specs).
 *
 * In MCUXpresso, the "newlib nohost" library provides _sbrk. With plain GCC we
 * provide it here, bounded by the heap region defined in lpc55s69_calc.ld.
 * File and console I/O (_open, _close, _read, _write) live in source/sysdep.c.
 */
#include <errno.h>
#include <stddef.h>
#include <sys/stat.h>

extern char _pvHeapStart;
extern char _pvHeapLimit;

/* stdio asks these to choose a buffering mode: 0-2 are the UART console,
 * the other descriptors are FatFs files (block devices, fully buffered) */
int _isatty(int fd)
{
    return fd >= 0 && fd < 3;
}

int _fstat(int fd, struct stat *st)
{
    st->st_mode = (fd >= 0 && fd < 3) ? S_IFCHR : S_IFREG;
    return 0;
}

/* no seeking: calc only reads and writes files sequentially */
int _lseek(int fd, int offset, int whence)
{
    (void)fd; (void)offset; (void)whence;
    errno = ESPIPE;
    return -1;
}

int _getpid(void)
{
    return 1;
}

int _kill(int pid, int sig)
{
    (void)pid; (void)sig;
    errno = EINVAL;
    return -1;
}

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
