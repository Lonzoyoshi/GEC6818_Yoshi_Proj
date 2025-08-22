#include "ts.h"
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <linux/input.h>

// 触摸屏文件描述符
int ts_fd = 0;

// 打开触摸屏设备
int ts_open(void)
{
	ts_fd = open("/dev/input/event0", O_RDONLY);
	if (ts_fd < 0)
	{
		perror("打开触摸屏失败");
		return -1;
	}
	return 0;
}

// 关闭触摸屏设备
int ts_close(void)
{
	if (ts_fd == 0)
	{
		printf("触摸屏未打开\n");
		return -1;
	}
	close(ts_fd);
	ts_fd = 0;
	return 0;
}

// 获取触摸坐标（阻塞，直到松手）
int get_xy(int *x, int *y)
{
	struct input_event ev;
	int tx = -1, ty = -1;
	while (1)
	{
		read(ts_fd, &ev, sizeof(ev));
		if (ev.type == EV_ABS && ev.code == ABS_X)
			tx = ev.value * 800 / 1024;
		else if (ev.type == EV_ABS && ev.code == ABS_Y)
			ty = ev.value * 480 / 600;
		else if (ev.type == EV_KEY && ev.code == BTN_TOUCH && ev.value == 0 && tx >= 0 && ty >= 0)
			break;
	}
	*x = tx;
	*y = ty;
	return 0;
}
