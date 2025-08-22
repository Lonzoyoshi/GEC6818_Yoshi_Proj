#include "camera_app.h"
#include "lcd.h"
#include "ts.h"
#include "font.h"
#include "yuyv.h"
#include "album.h"
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdint.h>
#include <errno.h>
#include <sys/select.h>

// 全局缓存远程摄像头最新JPEG帧及其互斥锁
unsigned char *last_remote_jpeg = NULL;
int last_remote_jpeg_size = 0;
pthread_mutex_t last_jpeg_mutex = PTHREAD_MUTEX_INITIALIZER;

extern int ts_fd;

// 摄像头应用按钮定义（四个按钮布局，shot替换autoplay位置）
CameraButton btn_camera_mic = {0, 440, 200, 40, "/root/jpg_album_t/static/mic.jpg"};
CameraButton btn_shot = {200, 440, 200, 40, "/root/jpg_album_t/static/shot.jpg"};
CameraButton btn_camera_home = {400, 440, 200, 40, "/root/jpg_album_t/static/home.jpg"};
CameraButton btn_camera_album = {600, 440, 200, 40, "/root/jpg_album_t/static/back.jpg"};
// TCP语音按钮定义

// 线程相关全局变量
pthread_t camera_thread;
int camera_running = 0;
pthread_mutex_t camera_mutex = PTHREAD_MUTEX_INITIALIZER;

// 远程摄像头线程相关变量
typedef struct {
    pthread_t thread;
    int running;
    pthread_mutex_t mutex;
} RemoteCameraState;
static RemoteCameraState remote_camera_state = {0, 0, PTHREAD_MUTEX_INITIALIZER};

// 语音识别相关外部变量
extern void voice_recognition_app(void);
extern char voice_recognition_result[4096];
extern int need_enter_album;

// 判断触摸点是否在按钮内
static int is_in_camera_button(CameraButton *btn, int x, int y)
{
    return (x >= btn->x && x < btn->x + btn->w && y >= btn->y && y < btn->y + btn->h);
}

// 绘制摄像头应用底部按钮
static void draw_camera_buttons(void)
{
    lcd_draw_jpg(btn_camera_mic.x, btn_camera_mic.y, btn_camera_mic.img);
    lcd_draw_jpg(btn_shot.x, btn_shot.y, btn_shot.img);
    lcd_draw_jpg(btn_camera_home.x, btn_camera_home.y, btn_camera_home.img);
    lcd_draw_jpg(btn_camera_album.x, btn_camera_album.y, btn_camera_album.img);
}

// 自动尝试摄像头节点
static const char* try_all_video_nodes(void) {
    static char dev_name[32];
    for (int i = 0; i < 8; i++) {
        snprintf(dev_name, sizeof(dev_name), "/dev/video%d", i);
        int ret = linux_v4l2_yuyv_init(dev_name);
        if (ret == 0) {
            printf("[INFO] 成功打开摄像头: %s\n", dev_name);
            // 记得还要启动采集
            ret = linux_v4l2_start_yuyv_capturing();
            if (ret == 0) {
                return dev_name;
            } else {
                printf("[WARN] %s 采集启动失败，尝试下一个节点\n", dev_name);
            }
        } else {
            printf("[WARN] %s 初始化失败，错误码: %d\n", dev_name, ret);
        }
    }
    return NULL;
}

// 远程摄像头线程
void* remote_camera_thread_func(void* arg) {
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("[DEBUG] socket");
        return NULL;
    }
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(50026);
    int pton_ret = inet_pton(AF_INET, "169.254.10.23", &server_addr.sin_addr);
    if (pton_ret <= 0) {
        perror("[DEBUG] inet_pton error");
        close(sockfd);
        return NULL;
    }
    if (connect(sockfd, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("[DEBUG] connect");
        close(sockfd);
        return NULL;
    }
    while (1) {
        pthread_mutex_lock(&remote_camera_state.mutex);
        int running = remote_camera_state.running;
        pthread_mutex_unlock(&remote_camera_state.mutex);
        if (!running) break;
        // 1. 读4字节长度（带超时）
        uint32_t len;
        int n = 0, total = 0;
        char *p = (char*)&len;
        while (total < 4) {
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(sockfd, &rfds);
            struct timeval tv = {0, 50000};
            int sel = select(sockfd+1, &rfds, NULL, NULL, &tv);
            if (sel < 0) {
                perror("[DEBUG] select");
                close(sockfd);
                return NULL;
            } else if (sel == 0) {
                pthread_mutex_lock(&remote_camera_state.mutex);
                running = remote_camera_state.running;
                pthread_mutex_unlock(&remote_camera_state.mutex);
                if (!running) break;
                continue;
            }
            n = read(sockfd, p + total, 4 - total);
            if (n <= 0) goto cleanup;
            total += n;
        }
        if (!running) break;
        len = ntohl(len);
        // 2. 读JPEG数据
        unsigned char *buf = malloc(len);
        int recvd = 0;
        while (recvd < len) {
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(sockfd, &rfds);
            struct timeval tv = {0, 50000};
            int sel = select(sockfd+1, &rfds, NULL, NULL, &tv);
            if (sel < 0) {
                perror("[DEBUG] select");
                free(buf);
                close(sockfd);
                return NULL;
            } else if (sel == 0) {
                pthread_mutex_lock(&remote_camera_state.mutex);
                running = remote_camera_state.running;
                pthread_mutex_unlock(&remote_camera_state.mutex);
                if (!running) break;
                continue;
            }
            int m = read(sockfd, buf + recvd, len - recvd);
            if (m <= 0) goto cleanup;
            recvd += m;
        }
        if (!running) { free(buf); break; }
        pthread_mutex_lock(&last_jpeg_mutex);
        if (last_remote_jpeg) free(last_remote_jpeg);
        last_remote_jpeg = malloc(len);
        memcpy(last_remote_jpeg, buf, len);
        last_remote_jpeg_size = len;
        pthread_mutex_unlock(&last_jpeg_mutex);
        // 3. 保存到static目录
        char filename[128] = "/root/jpg_album_t/static/remote_camera.jpg";
        FILE *fp = fopen(filename, "wb");
        fwrite(buf, 1, len, fp);
        fclose(fp);
        // 4. 显示
        lcd_draw_jpg_zoom(200, 80, 400, 240, filename);
        free(buf);
    }
cleanup:
    close(sockfd);
    return NULL;
}

// 摄像头应用主函数
int show_camera_app(void)
{
    // 显示背景
    lcd_clear(0x000000);
    lcd_draw_jpg(0, 0, "/root/jpg_album_t/static/background.jpg");
    // 绘制底部按钮
    draw_camera_buttons();
    // 启动远程摄像头预览
    pthread_mutex_lock(&remote_camera_state.mutex);
    if (!remote_camera_state.running) {
        remote_camera_state.running = 1;
        pthread_create(&remote_camera_state.thread, NULL, remote_camera_thread_func, NULL);
    }
    pthread_mutex_unlock(&remote_camera_state.mutex);

    while (1)
    {
        int x, y;
        get_xy(&x, &y);
        if (is_in_camera_button(&btn_camera_mic, x, y))
        {
            // 停止远程摄像头线程
            pthread_mutex_lock(&remote_camera_state.mutex);
            if (remote_camera_state.running) {
                remote_camera_state.running = 0;
                pthread_mutex_unlock(&remote_camera_state.mutex);
                pthread_join(remote_camera_state.thread, NULL);
            } else {
                pthread_mutex_unlock(&remote_camera_state.mutex);
            }
            // 语音识别
            voice_recognition_app();
            // 语音指令处理
            if (strstr(voice_recognition_result, "拍照") != NULL) {
                memset(voice_recognition_result, 0, sizeof(voice_recognition_result));
                // 拍照功能移除，改为直接调用相册
                return show_album_app();
            } else if (strstr(voice_recognition_result, "返回") != NULL) {
                memset(voice_recognition_result, 0, sizeof(voice_recognition_result));
                return 0; // 返回主界面
            } else if (need_enter_album || (strstr(voice_recognition_result, "进入相册") != NULL)) {
                need_enter_album = 0;
                memset(voice_recognition_result, 0, sizeof(voice_recognition_result));
                return show_album_app();
            }
            return 0;
        }
        if (is_in_camera_button(&btn_shot, x, y)) {
            // 保存当前帧
            pthread_mutex_lock(&last_jpeg_mutex);
            if (last_remote_jpeg && last_remote_jpeg_size > 0) {
                char filename[256];
                time_t now = time(NULL);
                struct tm *t = localtime(&now);
                snprintf(filename, sizeof(filename), "/root/jpg_album_t/static/remote_photo_%04d%02d%02d_%02d%02d%02d.jpg",
                         t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
                         t->tm_hour, t->tm_min, t->tm_sec);
                FILE *fp = fopen(filename, "wb");
                if (fp) {
                    fwrite(last_remote_jpeg, 1, last_remote_jpeg_size, fp);
                    fclose(fp);
                    printf("[DEBUG] Saved remote photo: %s\n", filename);
                    Display_characterX(300, 200, "拍照成功!", 0x00ff00, 2);
                    usleep(1000000);
                }
            }
            pthread_mutex_unlock(&last_jpeg_mutex);
        }
        if (is_in_camera_button(&btn_camera_home, x, y)) {
            // 停止远程摄像头线程
            pthread_mutex_lock(&remote_camera_state.mutex);
            if (remote_camera_state.running) {
                remote_camera_state.running = 0;
                pthread_mutex_unlock(&remote_camera_state.mutex);
                pthread_join(remote_camera_state.thread, NULL);
            } else {
                pthread_mutex_unlock(&remote_camera_state.mutex);
            }
            return 0; // 返回主界面
        }
        if (is_in_camera_button(&btn_camera_album, x, y)) {
            // 停止远程摄像头线程
            pthread_mutex_lock(&remote_camera_state.mutex);
            if (remote_camera_state.running) {
                remote_camera_state.running = 0;
                pthread_mutex_unlock(&remote_camera_state.mutex);
                pthread_join(remote_camera_state.thread, NULL);
            } else {
                pthread_mutex_unlock(&remote_camera_state.mutex);
            }
            return show_album_app(); // 进入相册
        }
    }
}