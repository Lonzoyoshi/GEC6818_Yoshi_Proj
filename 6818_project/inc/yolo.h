#ifndef YOLO_H
#define YOLO_H

// 拍照并TFTP传输图片到PC，循环1-5
void yolo_capture_and_send_loop(const char *tftp_ip);

int show_yolo_simple_app(void);

#endif