#include <stdio.h>
#include "lcd.h"
#include "ts.h"
#include "album.h"
#include "camera_app.h"
#include "font.h" // 字库
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "yolo.h"
#include <pthread.h>

// 声明lcd_buf用于桌面绘制
extern int *lcd_buf;

// 桌面按钮
Button btn_album = {100, 120, 120, 120, "/root/jpg_album_t/static/album_icon.jpg"};
Button btn_camera = {300, 120, 120, 120, "/root/jpg_album_t/static/camera.jpg"};
Button btn_shutdown = {800 - 64 - 10, 10, 64, 64, "/root/jpg_album_t/static/shutdown.jpg"};
Button btn_voice = {0, 0, 120, 50, "/root/jpg_album_t/static/voice.jpg"}; // 录音按钮放在(0,0)
// 新增TCP语音按钮（无图片，仅区域）
Button btn_voice_tcp;
Button btn_yolo = {500, 120, 120, 120, "/root/jpg_album_t/static/yolo.jpg"};
// 判断触摸点是否在按钮内
static int is_in_button(Button *btn, int x, int y)
{
	return (x >= btn->x && x < btn->x + btn->w && y >= btn->y && y < btn->y + btn->h);
}

// 显示桌面界面
static void show_desktop(void)
{
    // 动态设置TCP语音按钮区域
    btn_voice_tcp.x = btn_voice.x + btn_voice.w + 10;
    btn_voice_tcp.y = btn_voice.y;
    btn_voice_tcp.w = btn_voice.w;
    btn_voice_tcp.h = btn_voice.h;
    btn_voice_tcp.img = NULL;

    printf("[DEBUG] lcd_clear\n");
    lcd_clear(0x000000);

    printf("[DEBUG] lcd_draw_jpg bg\n");
    lcd_draw_jpg(0, 0, "/root/jpg_album_t/static/bg.jpg");

    printf("[DEBUG] lcd_draw_jpg album\n");
    lcd_draw_jpg(btn_album.x, btn_album.y, btn_album.img);

    printf("[DEBUG] lcd_draw_jpg camera\n");
    lcd_draw_jpg(btn_camera.x, btn_camera.y, btn_camera.img);

    printf("[DEBUG] lcd_draw_jpg yolo\n");
    lcd_draw_jpg(btn_yolo.x, btn_yolo.y, btn_yolo.img);

    printf("[DEBUG] lcd_draw_jpg shutdown\n");
    lcd_draw_jpg(btn_shutdown.x, btn_shutdown.y, btn_shutdown.img);

    printf("[DEBUG] lcd_draw_jpg zoom voice\n");
    lcd_draw_jpg_zoom(btn_voice.x, btn_voice.y, btn_voice.w, btn_voice.h, btn_voice.img);

    // 新增：在TCP语音按钮区域绘制一个矩形框和文字
    int x0 = btn_voice_tcp.x, y0 = btn_voice_tcp.y, w = btn_voice_tcp.w, h = btn_voice_tcp.h;
    int color = 0x00ff00; // 绿色
    if (lcd_buf == NULL) {
        printf("[ERROR] lcd_buf is NULL!\n");
        return;
    }
    for (int i = 0; i < w; i++) {
        int px = x0 + i;
        if (px >= 0 && px < 800) {
            if (y0 >= 0 && y0 < 480)
                lcd_buf[y0 * 800 + px] = color; // 上边
            if ((y0 + h - 1) >= 0 && (y0 + h - 1) < 480)
                lcd_buf[(y0 + h - 1) * 800 + px] = color; // 下边
        }
    }
    for (int j = 0; j < h; j++) {
        int py = y0 + j;
        if (py >= 0 && py < 480) {
            if (x0 >= 0 && x0 < 800)
                lcd_buf[py * 800 + x0] = color; // 左边
            if ((x0 + w - 1) >= 0 && (x0 + w - 1) < 800)
                lcd_buf[py * 800 + x0 + w - 1] = color; // 右边
        }
    }
    

    printf("[DEBUG] show_desktop end\n");
}

// TCP相关
int sockfd;
char voice_recognition_result[4096] = ""; // 添加全局变量存储语音识别结果
int need_enter_album = 0; // 新增全局标志

void tcp_init(void) {
    printf("[DEBUG] tcp_init: socket\n");
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = inet_addr("169.254.143.118");
    addr.sin_port = htons(50021);
    while (1) {
        printf("[DEBUG] tcp_init: connect\n");
        int ret = connect(sockfd, (struct sockaddr *)&addr, sizeof(addr));
        if (ret < 0) {
            perror("连接失败");
        } else {
            printf("[DEBUG] tcp_init: 连接成功\n");
            break;
        }
        sleep(1);
    }
    char recvbuf[100];
    bzero(recvbuf, 100);
    if (read(sockfd, recvbuf, 100) > 0) {
        printf("连接服务器：%s\n", recvbuf);
    }
}
void tcp_close(void) {
    printf("关闭连接\n");
    close(sockfd);
}

// 语音录音识别界面
void voice_recognition_app(void) {
    printf("[DEBUG] voice_recognition_app: tcp_init\n");
    tcp_init();
    lcd_clear(0x000000);
    char recvbuf[4096];
    int x, y;

    // 录音流程
    // Display_characterX(100, 100, "点击屏幕开始录音", 0xffffff, 2);
    printf("[DEBUG] 等待第一次点击\n");
    get_xy(&x, &y);
    printf("[DEBUG] 开始录音\n");
    system("arecord -c1 -r16000 -twav -fS16_LE 1.wav &");

    lcd_clear(0x000000);
    // Display_characterX(100, 100, "再次点击屏幕停止录音并上传", 0xffffff, 2);
    printf("[DEBUG] 等待第二次点击\n");
    get_xy(&x, &y);
    printf("[DEBUG] 停止录音并上传\n");
    system("killall -2 arecord");
    system("tftp 169.254.143.116 -p -l 1.wav");

    // 通知服务器
    printf("[DEBUG] 发送录音完成\n");
    send(sockfd, "录音完成", strlen("录音完成"), 0);

    // 等待服务器回复
    bzero(recvbuf, 4096);
    // Display_characterX(100, 200, "等待服务器识别...", 0xffffff, 2);
    printf("[DEBUG] 等待服务器回复\n");
    recv(sockfd, recvbuf, 4096, 0);

    lcd_clear(0x000000);
    // Display_characterX(100, 300, "识别结果：", 0xffffff, 2);
    // Display_characterX(100, 350, recvbuf, 0x00ff00, 2);
    printf("[DEBUG] 识别结果：%s\n", recvbuf);

    // 保存识别结果到全局变量
    strcpy(voice_recognition_result, recvbuf);

    sleep(3); // 显示3秒
    tcp_close();
    // 语音识别后设置进入相册标志，由主循环统一跳转
    if (strstr(voice_recognition_result, "进入相册") != NULL) {
        printf("[DEBUG] 语音识别后设置进入相册标志\n");
        memset(voice_recognition_result, 0, sizeof(voice_recognition_result));
        need_enter_album = 1;
    }
}

// 移除yolo线程和show_yolo_app的实现，直接调用yolo.c中的show_yolo_app

void voice_recognition_app_tcp(void) {
    printf("[DEBUG] 进入 voice_recognition_app_tcp\n");
    int x, y;

    // 1. 等待用户点击开始录音
    lcd_clear(0x000000); // 黑屏提示
    printf("[TCP] 点击屏幕开始录音\n");
    get_xy(&x, &y);

    // 2. 开始录音
    lcd_clear(0x000000); // 黑屏提示
    printf("[TCP] 开始录音\n");
    system("arecord -c1 -r16000 -twav -fS16_LE 1.wav &");

    // 3. 等待用户点击停止
    printf("[TCP] 再次点击屏幕停止录音\n");
    get_xy(&x, &y);

    // 4. 停止录音
    lcd_clear(0x000000); // 黑屏提示
    printf("[TCP] 停止录音\n");
    system("killall -2 arecord");

    // 5. 发送录音（TCP方式）
    printf("[TCP] 正在通过TCP上传录音...\n");
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    printf("step8: socket created, sock=%d\n", sock);

    struct sockaddr_in addr = {0};
    printf("step9: struct sockaddr_in zeroed\n");
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(50021);
    printf("step10: set family/port\n");
    inet_pton(AF_INET, "169.254.10.23", &addr.sin_addr);
    printf("step11: inet_pton done\n");

    if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("connect");
        printf("step12: connect failed\n");
        close(sock);
        return;
    }
    printf("step12: connect ok\n");

    FILE *rec = fopen("1.wav", "rb");
    printf("step13: fopen rec=%p\n", rec);
    if (!rec) {
        perror("fopen");
        close(sock);
        return;
    }

    char buf[8192];
    ssize_t n;
    while ((n = fread(buf, 1, sizeof(buf), rec)) > 0)
        send(sock, buf, n, 0);
    fclose(rec);
    shutdown(sock, SHUT_WR);
    printf("step14: wav sent and shutdown write\n");

    char recvbuf[4096];
    // 等待服务器回复
    bzero(recvbuf, 4096);
    printf("[DEBUG] 等待服务器回复\n");
    n = recv(sock, recvbuf, sizeof(recvbuf)-1, 0);
    if (n > 0) {
        recvbuf[n] = 0;
        printf("[DEBUG] 识别结果：%s\n", recvbuf);
    } else {
        strcpy(recvbuf, "未收到识别结果");
    }
    close(sock);
    printf("step15: socket closed\n");
    // 语音识别后设置进入相册标志，由主循环统一跳转
    // 去掉所有空格再判断
    char tmpbuf[4096];
    int j = 0;
    for (int i = 0; recvbuf[i] != 0 && j < sizeof(tmpbuf)-1; i++) {
        if (recvbuf[i] != ' ')
            tmpbuf[j++] = recvbuf[i];
    }
    tmpbuf[j] = 0;

    if (strstr(tmpbuf, "进入相册") != NULL) {
        printf("[DEBUG] 语音识别后设置进入相册标志\n");
        memset(recvbuf, 0, sizeof(recvbuf));
        need_enter_album = 1;
    }
}

extern pthread_t remote_yolo_thread;
extern int remote_yolo_running;
extern pthread_mutex_t remote_yolo_mutex;
extern void* remote_yolo_thread_func(void* arg);

int main(void)
{
	printf("[DEBUG] lcd_open\n");
	lcd_open();
	printf("[DEBUG] ts_open\n");
	ts_open();
	printf("[DEBUG] Init_Font\n");
	int font_ret = Init_Font();
	printf("[DEBUG] Init_Font return: %d\n", font_ret);
	if (font_ret != 0) {
	    printf("[ERROR] Init_Font failed!\n");
	    return -1;
	}
	printf("[DEBUG] 进入主循环\n");
	while (1)
	{
		printf("[DEBUG] show_desktop\n");
		show_desktop();
		int x = 0, y = 0;
		if (!need_enter_album) {
			get_xy(&x, &y);
			printf("[DEBUG] x=%d, y=%d\n", x, y);
		}
		if (is_in_button(&btn_album, x, y) || need_enter_album)
		{
			printf("[DEBUG] 进入相册\n");
			need_enter_album = 0; // 清除标志
			int ret = show_album_app();
			if (ret == 2)
			{
				// 相册应用请求语音识别
				printf("[DEBUG] 相册应用请求语音识别\n");
				voice_recognition_app();
			}
		}
		else if (is_in_button(&btn_camera, x, y))
		{
			printf("[DEBUG] 进入摄像头\n");
			int ret = show_camera_app();
			if (ret == 2)
			{
				// 摄像头应用请求语音识别
				printf("[DEBUG] 摄像头应用请求语音识别\n");
				voice_recognition_app();
			}
		}
        else if (is_in_button(&btn_yolo, x, y))
		{
			printf("[DEBUG] 进入yolo识别\n");
			show_yolo_simple_app();
		}
		else if (is_in_button(&btn_voice, x, y))
		{
			printf("[DEBUG] 进入语音识别\n");
			voice_recognition_app();
		}
        // 新增：TCP语音按钮区域
        else if (is_in_button(&btn_voice_tcp, x, y))
        {
            printf("[DEBUG] 进入TCP语音识别\n");
            voice_recognition_app_tcp();
        }
		else if (is_in_button(&btn_shutdown, x, y))
		{
			printf("[DEBUG] 关机\n");
			lcd_clear(0x000000);
			break;
		}
	}
	printf("[DEBUG] UnInit_Font\n");
	UnInit_Font(); // 关闭字库
	printf("[DEBUG] lcd_close\n");
	lcd_close();
	printf("[DEBUG] ts_close\n");
	ts_close();
	printf("[DEBUG] 程序结束\n");
	return 0;
}