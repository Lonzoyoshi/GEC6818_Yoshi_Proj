#ifndef CAMERA_APP_H
#define CAMERA_APP_H

#include "album.h"

// 摄像头应用按钮结构
typedef struct {
    int x, y, w, h;
    const char *img;
} CameraButton;

// 摄像头应用主函数
int show_camera_app(void);

#endif // CAMERA_APP_H 