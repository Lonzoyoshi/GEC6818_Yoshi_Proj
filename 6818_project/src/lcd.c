#include "lcd.h"
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <jpeglib.h>
#include <stdlib.h>
#include <string.h>

// LCD文件描述符和缓冲区指针
int lcd_fd = 0;
int *lcd_buf = NULL;

// 打开LCD屏幕
int lcd_open(void)
{
	lcd_fd = open("/dev/fb0", O_RDWR);
	if (lcd_fd < 0)
	{
		perror("打开LCD失败");
		return -1;
	}
	lcd_buf = mmap(NULL, 800 * 480 * 4, PROT_READ | PROT_WRITE, MAP_SHARED, lcd_fd, 0);
	if (lcd_buf == MAP_FAILED)
	{
		perror("映射LCD失败");
		return -1;
	}
	return 0;
}

// 关闭LCD屏幕
int lcd_close(void)
{
	if (lcd_buf == NULL)
	{
		printf("LCD未打开\n");
		return -1;
	}
	munmap(lcd_buf, 800 * 480 * 4);
	close(lcd_fd);
	lcd_buf = NULL;
	lcd_fd = 0;
	return 0;
}

// 清屏
int lcd_clear(int color)
{
	if (lcd_buf == NULL)
	{
		printf("LCD未打开\n");
		return -1;
	}
	for (int i = 0; i < 800 * 480; i++)
		lcd_buf[i] = color;
	return 0;
}

// 显示JPG图片到指定位置
int lcd_draw_jpg(int x_s, int y_s, const char *pathname)
{
	if (lcd_buf == NULL)
	{
		printf("LCD未打开\n");
		return -1;
	}

	int jpg_fd = open(pathname, O_RDONLY);
	if (jpg_fd < 0)
	{
		perror("打开JPG图片失败");
		return -1;
	}

	int jpg_size = lseek(jpg_fd, 0, SEEK_END);
	lseek(jpg_fd, 0, SEEK_SET);
	unsigned char *jpg_buf = malloc(jpg_size);
	read(jpg_fd, jpg_buf, jpg_size);

	struct jpeg_decompress_struct cinfo;
	struct jpeg_error_mgr jerr;
	cinfo.err = jpeg_std_error(&jerr);
	jpeg_create_decompress(&cinfo);
	jpeg_mem_src(&cinfo, jpg_buf, jpg_size);
	jpeg_read_header(&cinfo, TRUE);
	jpeg_start_decompress(&cinfo);

	int width = cinfo.output_width;
	int height = cinfo.output_height;
	int row_stride = width * cinfo.output_components;
	unsigned char *rowptr = malloc(row_stride);

	for (int y = 0; y < height; y++)
	{
		jpeg_read_scanlines(&cinfo, &rowptr, 1);
		for (int x = 0; x < width; x++)
		{
			int lcd_x = x_s + x;
			int lcd_y = y_s + y;
			if (lcd_x >= 0 && lcd_x < 800 && lcd_y >= 0 && lcd_y < 480)
			{
				int r = rowptr[x * 3];
				int g = rowptr[x * 3 + 1];
				int b = rowptr[x * 3 + 2];
				lcd_buf[lcd_y * 800 + lcd_x] = (r << 16) | (g << 8) | b;
			}
		}
	}

	free(rowptr);
	jpeg_finish_decompress(&cinfo);
	jpeg_destroy_decompress(&cinfo);
	close(jpg_fd);
	free(jpg_buf);

	return 0;
}

int lcd_draw_jpg_zoom(int x0, int y0, int w, int h, const char *pathname)
{
	if (lcd_buf == NULL)
	{
		printf("LCD未打开\n");
		return -1;
	}

	int jpg_fd = open(pathname, O_RDONLY);
	if (jpg_fd < 0)
	{
		perror("打开JPG图片失败");
		return -1;
	}

	int jpg_size = lseek(jpg_fd, 0, SEEK_END);
	lseek(jpg_fd, 0, SEEK_SET);
	unsigned char *jpg_buf = malloc(jpg_size);
	read(jpg_fd, jpg_buf, jpg_size);

	struct jpeg_decompress_struct cinfo;
	struct jpeg_error_mgr jerr;
	cinfo.err = jpeg_std_error(&jerr);
	jpeg_create_decompress(&cinfo);
	jpeg_mem_src(&cinfo, jpg_buf, jpg_size);
	jpeg_read_header(&cinfo, TRUE);
	jpeg_start_decompress(&cinfo);

	int src_w = cinfo.output_width;
	int src_h = cinfo.output_height;
	int row_stride = src_w * cinfo.output_components;
	unsigned char *rowptr = malloc(row_stride);
	unsigned char *rgb_buf = malloc(src_w * src_h * 3);

	// 读取全部像素到rgb_buf
	for (int y = 0; y < src_h; y++)
	{
		jpeg_read_scanlines(&cinfo, &rowptr, 1);
		memcpy(rgb_buf + y * src_w * 3, rowptr, src_w * 3);
	}

	// 缩放并写入LCD
	for (int y = 0; y < h; y++)
	{
		int src_y = y * src_h / h;
		for (int x = 0; x < w; x++)
		{
			int src_x = x * src_w / w;
			int r = rgb_buf[(src_y * src_w + src_x) * 3];
			int g = rgb_buf[(src_y * src_w + src_x) * 3 + 1];
			int b = rgb_buf[(src_y * src_w + src_x) * 3 + 2];
			int lcd_x = x0 + x;
			int lcd_y = y0 + y;
			if (lcd_x >= 0 && lcd_x < 800 && lcd_y >= 0 && lcd_y < 480)
				lcd_buf[lcd_y * 800 + lcd_x] = (r << 16) | (g << 8) | b;
		}
	}

	free(rgb_buf);
	free(rowptr);
	jpeg_finish_decompress(&cinfo);
	jpeg_destroy_decompress(&cinfo);
	close(jpg_fd);
	free(jpg_buf);

	return 0;
}

// 显示摄像头数据
int lcd_draw_camera(int x, int y, int w, int h, unsigned char *data, int size)
{
	if (lcd_buf == NULL)
	{
		printf("LCD未打开\n");
		return -1;
	}

	// 使用JPEG解码器解码摄像头数据
	struct jpeg_decompress_struct cinfo;
	struct jpeg_error_mgr jerr;
	cinfo.err = jpeg_std_error(&jerr);
	jpeg_create_decompress(&cinfo);
	jpeg_mem_src(&cinfo, data, size);
	jpeg_read_header(&cinfo, TRUE);
	jpeg_start_decompress(&cinfo);

	int src_w = cinfo.output_width;
	int src_h = cinfo.output_height;
	int row_stride = src_w * cinfo.output_components;
	unsigned char *rowptr = malloc(row_stride);
	unsigned char *rgb_buf = malloc(src_w * src_h * 3);

	// 读取全部像素到rgb_buf
	for (int y_src = 0; y_src < src_h; y_src++)
	{
		jpeg_read_scanlines(&cinfo, &rowptr, 1);
		memcpy(rgb_buf + y_src * src_w * 3, rowptr, src_w * 3);
	}

	// 缩放并写入LCD
	for (int y_dst = 0; y_dst < h; y_dst++)
	{
		int src_y = y_dst * src_h / h;
		for (int x_dst = 0; x_dst < w; x_dst++)
		{
			int src_x = x_dst * src_w / w;
			int r = rgb_buf[(src_y * src_w + src_x) * 3];
			int g = rgb_buf[(src_y * src_w + src_x) * 3 + 1];
			int b = rgb_buf[(src_y * src_w + src_x) * 3 + 2];
			int lcd_x = x + x_dst;
			int lcd_y = y + y_dst;
			if (lcd_x >= 0 && lcd_x < 800 && lcd_y >= 0 && lcd_y < 480)
				lcd_buf[lcd_y * 800 + lcd_x] = (r << 16) | (g << 8) | b;
		}
	}

	free(rgb_buf);
	free(rowptr);
	jpeg_finish_decompress(&cinfo);
	jpeg_destroy_decompress(&cinfo);

	return 0;
}