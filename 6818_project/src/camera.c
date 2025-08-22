#include "yuyv.h"
#include <stdio.h>

//摄像头初始化
// void camera_open(void)
// {
// 	//2.初始化摄像头设备
// 	linux_v4l2_yuyv_init("/dev/video7");
// 	//3.启动摄像头，开始采集
// 	linux_v4l2_start_yuyv_capturing();
// }

//关闭摄像头
void camera_close(void)
{
	//6.停止摄像头
	linux_v4l2_yuyv_quit();
}
