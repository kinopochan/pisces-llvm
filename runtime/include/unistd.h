#ifndef _UNISTD_H
#define _UNISTD_H
#include <stddef.h>
#include <sys/types.h>
int isatty(int); int usleep(unsigned); unsigned sleep(unsigned); int unlink(const char *);
#endif
