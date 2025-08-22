#ifndef __LCD_H
#define __LCD_H

#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <stdlib.h>
#include "jpeglib.h"

int lcd_open(void);
int lcd_draw_color(int x, int y, int color);
int lcd_close(void);
int lcd_draw_bmp(int x_s, int y_s, char *bmppath);
int lcd_clear(int color);
int lcd_draw_jpg(int x_s, int y_s, const char *pathname);
int lcd_draw_jpg_zoom(int x, int y, int w, int h, const char *pathname);
int lcd_draw_camera(int x, int y, int w, int h, unsigned char *data, int size);

#endif
