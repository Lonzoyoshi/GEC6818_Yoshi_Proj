#ifndef __TS_H
#define __TS_H

#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <linux/input.h>

int ts_open(void);
int ts_close(void);
int get_xy(int *x, int *y);

#endif
