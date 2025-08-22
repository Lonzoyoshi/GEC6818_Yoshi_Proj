#include "yolo.h"
#include "lcd.h"
#include "ts.h"
#include "font.h"
#include "yuyv.h"
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "album.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdint.h> // 加上这个
#include <errno.h> // 加上这个
#include <sys/select.h>

extern char voice_recognition_result[4096];
extern int need_enter_album;

struct PackHeader {
    uint32_t len;
};

// yolo界面按钮定义
static Button btn_yolo_mic = {0, 440, 200, 40, "/root/jpg_album_t/static/mic.jpg"};
static Button btn_yolo_shot = {200, 440, 200, 40, "/root/jpg_album_t/static/shot.jpg"};
static Button btn_yolo_back = {600, 440, 200, 40, "/root/jpg_album_t/static/back.jpg"};
static Button btn_yolo_home = {400, 440, 200, 40, "/root/jpg_album_t/static/home.jpg"};

// 线程相关变量
typedef struct {
    pthread_t thread;
    int running;
    pthread_mutex_t mutex;
} YoloPreviewState;

static YoloPreviewState yolo_preview_state = {0, 0, PTHREAD_MUTEX_INITIALIZER};

// 远程YOLO线程相关变量
pthread_t remote_yolo_thread;
int remote_yolo_running = 0;
pthread_mutex_t remote_yolo_mutex = PTHREAD_MUTEX_INITIALIZER;

// 远程YOLO全局缓冲区和互斥锁
unsigned char *last_remote_yolo_jpeg = NULL;
int last_remote_yolo_jpeg_size = 0;
pthread_mutex_t last_yolo_jpeg_mutex = PTHREAD_MUTEX_INITIALIZER;
volatile int yolo_need_redraw = 1;

// 判断是否在按钮区域
static int is_in_yolo_button(Button *btn, int x, int y) {
    return (x >= btn->x && x < btn->x + btn->w && y >= btn->y && y < btn->y + btn->h);
}

// 绘制yolo界面按钮
static void draw_yolo_buttons(void) {
    lcd_draw_jpg(btn_yolo_mic.x, btn_yolo_mic.y, btn_yolo_mic.img);
    lcd_draw_jpg(btn_yolo_shot.x, btn_yolo_shot.y, btn_yolo_shot.img);
    lcd_draw_jpg(btn_yolo_back.x, btn_yolo_back.y, btn_yolo_back.img);
    lcd_draw_jpg(btn_yolo_home.x, btn_yolo_home.y, btn_yolo_home.img);
}

// yolo预览线程
static void* yolo_preview_thread_func(void* arg) {
    struct jpg_data video_buf;
    int frame_count = 0;
    // 建立一次连接
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("socket");
        return NULL;
    }
    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(50025); 
    // inet_pton(AF_INET, "169.254.194.249", &server_addr.sin_addr); // 假设服务端IP是169.254.194.249
    inet_pton(AF_INET, "169.254.10.23", &server_addr.sin_addr); 


    if (connect(sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("connect");
        close(sockfd);
        return NULL;
    }

    while (1) {
        pthread_mutex_lock(&yolo_preview_state.mutex);
        if (!yolo_preview_state.running) {
            pthread_mutex_unlock(&yolo_preview_state.mutex);
            break;
        }
        pthread_mutex_unlock(&yolo_preview_state.mutex);
        // 采集一帧
        linux_v4l2_get_yuyv_data(&video_buf);
        // 发送帧长+JPEG
        uint32_t len = htonl(video_buf.jpg_size);
        send(sockfd, &len, 4, 0);
        send(sockfd, video_buf.jpg_data, video_buf.jpg_size, 0);
        usleep(50000); // 20fps
    }
    // 退出时关闭连接
    close(sockfd);
    pthread_exit(NULL);
    return NULL;
}

// 远程YOLO线程函数
void* remote_yolo_thread_func(void* arg) {
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("[DEBUG] socket");
        return NULL;
    }
    printf("[DEBUG] socket created, sockfd=%d\n", sockfd);
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(50025); // 服务机端口

    // -----------------------------------
    // 需要改动的地方
    int pton_ret = inet_pton(AF_INET, "169.254.10.23", &server_addr.sin_addr);
    // -----------------------------------

    printf("[DEBUG] inet_pton ret=%d, target IP=169.254.10.23, port=50025\n", pton_ret);
    if (pton_ret <= 0) {
        perror("[DEBUG] inet_pton error");
        close(sockfd);
        return NULL;
    }
    printf("[DEBUG] try connect...\n");
    int conn_ret = connect(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr));
    if (conn_ret < 0) {
        perror("[DEBUG] connect");
        printf("[DEBUG] connect failed, errno=%d\n", errno);
        close(sockfd);
        return NULL;
    }
    printf("[DEBUG] connect ok\n");

    while (1) {
        pthread_mutex_lock(&remote_yolo_mutex);
        int running = remote_yolo_running;
        pthread_mutex_unlock(&remote_yolo_mutex);
        if (!running) break;

        // 1. 读4字节长度（带超时）
        uint32_t len;
        int n = 0, total = 0;
        char *p = (char*)&len;
        while (total < 4) {
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(sockfd, &rfds);
            struct timeval tv = {0, 50000}; // 50ms
            int sel = select(sockfd+1, &rfds, NULL, NULL, &tv);
            if (sel < 0) {
                perror("[DEBUG] select");
                close(sockfd);
                return NULL;
            } else if (sel == 0) {
                // timeout, 检查退出
                pthread_mutex_lock(&remote_yolo_mutex);
                running = remote_yolo_running;
                pthread_mutex_unlock(&remote_yolo_mutex);
                if (!running) break;
                continue;
            }
            n = read(sockfd, p + total, 4 - total);
            if (n <= 0) goto cleanup;
            total += n;
        }
        if (!running) break;
        len = ntohl(len);

        // 2. 读JPEG数据（同理）
        unsigned char *buf = malloc(len);
        int recvd = 0;
        while (recvd < len) {
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(sockfd, &rfds);
            struct timeval tv = {0, 50000}; // 50ms
            int sel = select(sockfd+1, &rfds, NULL, NULL, &tv);
            if (sel < 0) {
                perror("[DEBUG] select");
                free(buf);
                close(sockfd);
                return NULL;
            } else if (sel == 0) {
                // timeout, 检查退出
                pthread_mutex_lock(&remote_yolo_mutex);
                running = remote_yolo_running;
                pthread_mutex_unlock(&remote_yolo_mutex);
                if (!running) break;
                continue;
            }
            int m = read(sockfd, buf + recvd, len - recvd);
            if (m <= 0) goto cleanup;
            recvd += m;
        }
        if (!running) { free(buf); break; }

        // 3. 保存到static目录
        char filename[128] = "/root/jpg_album_t/static/remote_yolo.jpg";
        FILE *fp = fopen(filename, "wb");
        fwrite(buf, 1, len, fp);
        fclose(fp);

        // 4. 缩放显示
        lcd_draw_jpg_zoom(200, 80, 400, 240, filename);
        free(buf);
    }
cleanup:
    close(sockfd);
    printf("[DEBUG] remote_yolo_thread_func exit\n");
    return NULL;
}

// 启动yolo预览
static void start_yolo_preview(void) {
    pthread_mutex_lock(&yolo_preview_state.mutex);
    if (!yolo_preview_state.running) {
        yolo_preview_state.running = 1;
        pthread_mutex_unlock(&yolo_preview_state.mutex);
        if (pthread_create(&yolo_preview_state.thread, NULL, yolo_preview_thread_func, NULL) != 0) {
            printf("[ERROR] Failed to create yolo preview thread\n");
            yolo_preview_state.running = 0;
        } else {
            printf("[DEBUG] Yolo preview thread started\n");
        }
    } else {
        pthread_mutex_unlock(&yolo_preview_state.mutex);
    }
}

// 停止yolo预览
static void stop_yolo_preview(void) {
    pthread_mutex_lock(&yolo_preview_state.mutex);
    if (yolo_preview_state.running) {
        yolo_preview_state.running = 0;
        pthread_mutex_unlock(&yolo_preview_state.mutex);
        pthread_join(yolo_preview_state.thread, NULL);
        printf("[DEBUG] Yolo preview thread stopped\n");
    } else {
        pthread_mutex_unlock(&yolo_preview_state.mutex);
    }
}

// yolo主界面
int show_yolo_simple_app(void) {
    lcd_clear(0x000000);
    lcd_draw_jpg(0, 0, "/root/jpg_album_t/static/bg.jpg");
    draw_yolo_buttons();
    while (1) {
        // 新增：主线程刷新LCD
        if (yolo_need_redraw) {
            pthread_mutex_lock(&last_yolo_jpeg_mutex);
            if (last_remote_yolo_jpeg && last_remote_yolo_jpeg_size > 0) {
                // 先保存JPEG到文件
                FILE *fp = fopen("/root/jpg_album_t/static/remote_yolo.jpg", "wb");
                fwrite(last_remote_yolo_jpeg, 1, last_remote_yolo_jpeg_size, fp);
                fclose(fp);
                lcd_clear(0x000000);
                lcd_draw_jpg(0, 0, "/root/jpg_album_t/static/bg.jpg");
                lcd_draw_jpg_zoom(200, 80, 400, 240, "/root/jpg_album_t/static/remote_yolo.jpg");
                draw_yolo_buttons();
            }
            pthread_mutex_unlock(&last_yolo_jpeg_mutex);
            yolo_need_redraw = 0;
        }
        // 新增：语音指令联动
        if (need_enter_album || (strstr(voice_recognition_result, "进入相册") != NULL)) {
            need_enter_album = 0;
            memset(voice_recognition_result, 0, sizeof(voice_recognition_result));
            return show_album_app();
        }
        if (strstr(voice_recognition_result, "返回") != NULL) {
            memset(voice_recognition_result, 0, sizeof(voice_recognition_result));
            return 0;
        }
        int x, y;
        get_xy(&x, &y);
        if (is_in_yolo_button(&btn_yolo_shot, x, y)) {
            pthread_mutex_lock(&remote_yolo_mutex);
            if (!remote_yolo_running) {
                remote_yolo_running = 1;
                pthread_create(&remote_yolo_thread, NULL, remote_yolo_thread_func, NULL);
            } else {
                remote_yolo_running = 0;
                pthread_mutex_unlock(&remote_yolo_mutex);
                pthread_join(remote_yolo_thread, NULL);
                continue;
            }
            pthread_mutex_unlock(&remote_yolo_mutex);
        } else if (is_in_yolo_button(&btn_yolo_back, x, y)) {
            pthread_mutex_lock(&remote_yolo_mutex);
            if (remote_yolo_running) {
                remote_yolo_running = 0;
                pthread_mutex_unlock(&remote_yolo_mutex);
                pthread_join(remote_yolo_thread, NULL);
            } else {
                pthread_mutex_unlock(&remote_yolo_mutex);
            }
            return 2;
        } else if (is_in_yolo_button(&btn_yolo_home, x, y)) {
            pthread_mutex_lock(&remote_yolo_mutex);
            if (remote_yolo_running) {
                remote_yolo_running = 0;
                pthread_mutex_unlock(&remote_yolo_mutex);
                pthread_join(remote_yolo_thread, NULL);
            } else {
                pthread_mutex_unlock(&remote_yolo_mutex);
            }
            return 0;
        }
    }
    return 0;
}
