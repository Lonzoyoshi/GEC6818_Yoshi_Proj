#include "album.h"
#include "lcd.h"
#include "ts.h"
#include "font.h" // 字库
#include <unistd.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <pthread.h>
#include <dirent.h>
#include <string.h>

extern char voice_recognition_result[4096];
extern int need_enter_album;
extern int ts_fd;
#define GRID_ROWS 2
#define GRID_COLS 4
#define GRID_PER_PAGE (GRID_ROWS * GRID_COLS)
#define GRID_IMG_W 140
#define GRID_IMG_H 100
#define GRID_X_GAP 20
#define GRID_Y_GAP 20
#define GRID_START_X 40
#define GRID_START_Y 60

// 按钮定义（四个按钮布局）
Button btn_mic = {0, 440, 200, 40, "/root/jpg_album_t/static/mic.jpg"};
Button btn_play = {200, 440, 200, 40, "/root/jpg_album_t/static/autoplay.jpg"};
Button btn_home = {400, 440, 200, 40, "/root/jpg_album_t/static/home.jpg"};
Button btn_back = {600, 440, 200, 40, "/root/jpg_album_t/static/back.jpg"};

// 相册图片数组（动态分配）
char **album_imgs = NULL;
int album_img_count = 0;
int album_img_capacity = 0;

// 扫描static目录中的图片文件
static void scan_album_images(void)
{
    DIR *dir;
    struct dirent *entry;
    char path[512];
    
    // 释放之前的数组
    if (album_imgs != NULL)
    {
        for (int i = 0; i < album_img_count; i++)
        {
            free(album_imgs[i]);
        }
        free(album_imgs);
        album_imgs = NULL;
        album_img_count = 0;
        album_img_capacity = 0;
    }
    
    // 初始化数组
    album_img_capacity = 20;
    album_imgs = malloc(album_img_capacity * sizeof(char*));
    
    dir = opendir("/root/jpg_album_t/static");
    if (dir == NULL)
    {
        printf("[ERROR] Cannot open static directory\n");
        return;
    }
    
    while ((entry = readdir(dir)) != NULL)
    {
        // 检查是否为jpg文件
        if (strstr(entry->d_name, ".jpg") != NULL)
        {
            // 跳过非图片文件
            if (strcmp(entry->d_name, "background.jpg") == 0 ||
                strcmp(entry->d_name, "bg.jpg") == 0 ||
                strcmp(entry->d_name, "album_icon.jpg") == 0 ||
                strcmp(entry->d_name, "shutdown.jpg") == 0 ||
                strcmp(entry->d_name, "voice.jpg") == 0 ||
                strcmp(entry->d_name, "camera.jpg") == 0 ||
                strcmp(entry->d_name, "shot.jpg") == 0 ||
                strcmp(entry->d_name, "album.jpg") == 0 ||
                strcmp(entry->d_name, "home.jpg") == 0 ||
                strcmp(entry->d_name, "back.jpg") == 0 ||
                strcmp(entry->d_name, "autoplay.jpg") == 0)
            {
                continue;
            }
            
            // 扩展数组容量
            if (album_img_count >= album_img_capacity)
            {
                album_img_capacity *= 2;
                album_imgs = realloc(album_imgs, album_img_capacity * sizeof(char*));
            }
            
            // 构建完整路径
            snprintf(path, sizeof(path), "/root/jpg_album_t/static/%s", entry->d_name);
            album_imgs[album_img_count] = strdup(path);
            album_img_count++;
        }
    }
    
    closedir(dir);
    printf("[DEBUG] Found %d album images\n", album_img_count);
}

// 线程相关全局变量
pthread_t autoplay_thread;
int autoplay_running = 0;
pthread_mutex_t autoplay_mutex = PTHREAD_MUTEX_INITIALIZER;
volatile int album_need_redraw = 1; // 新增
int current_img_idx = 0; // 新增，当前显示图片索引

// 绘制底部按钮（必须在autoplay_thread_func之前定义）
static void draw_bottom_buttons(void)
{
    lcd_draw_jpg(btn_mic.x, btn_mic.y, btn_mic.img);
    lcd_draw_jpg(btn_play.x, btn_play.y, btn_play.img);
    lcd_draw_jpg(btn_home.x, btn_home.y, btn_home.img);
    lcd_draw_jpg(btn_back.x, btn_back.y, btn_back.img);
}

// 判断触摸点是否在按钮内
static int is_in_button(Button *btn, int x, int y)
{
    return (x >= btn->x && x < btn->x + btn->w && y >= btn->y && y < btn->y + btn->h);
}

// 自动播放线程函数
static void* autoplay_thread_func(void* arg)
{
    while (1)
    {
        pthread_mutex_lock(&autoplay_mutex);
        if (!autoplay_running)
        {
            pthread_mutex_unlock(&autoplay_mutex);
            break;
        }
        pthread_mutex_unlock(&autoplay_mutex);
        // 切换到下一张图片
        current_img_idx = (current_img_idx + 1) % album_img_count;
        album_need_redraw = 1; // 通知主线程刷新
        usleep(1200000);
    }
    pthread_exit(NULL);
    return NULL;
}

// 启动自动播放
void start_autoplay(void)
{
    pthread_mutex_lock(&autoplay_mutex);
    if (!autoplay_running)
    {
        autoplay_running = 1;
        pthread_mutex_unlock(&autoplay_mutex);
        
        // 创建自动播放线程
        if (pthread_create(&autoplay_thread, NULL, autoplay_thread_func, NULL) != 0)
        {
            printf("[ERROR] Failed to create autoplay thread\n");
            autoplay_running = 0;
        }
        else
        {
            printf("[DEBUG] Autoplay thread started\n");
        }
    }
    else
    {
        pthread_mutex_unlock(&autoplay_mutex);
    }
}

// 停止自动播放
void stop_autoplay(void)
{
    pthread_mutex_lock(&autoplay_mutex);
    if (autoplay_running)
    {
        autoplay_running = 0;
        pthread_mutex_unlock(&autoplay_mutex);
        
        // 等待线程结束
        pthread_join(autoplay_thread, NULL);
        printf("[DEBUG] Autoplay thread stopped\n");
    }
    else
    {
        pthread_mutex_unlock(&autoplay_mutex);
    }
}

// 绘制网格页面
static void draw_grid_page(int page)
{
    lcd_clear(0x000000);
    lcd_draw_jpg(0, 0, "/root/jpg_album_t/static/background.jpg");
    int start = page * GRID_PER_PAGE;
    char numstr[8];
    for (int i = 0; i < GRID_PER_PAGE; i++)
    {
        int idx = start + i;
        if (idx >= album_img_count)
            break;
        int row = i / GRID_COLS;
        int col = i % GRID_COLS;
        int x = GRID_START_X + col * (GRID_IMG_W + GRID_X_GAP);
        int y = GRID_START_Y + row * (GRID_IMG_H + GRID_Y_GAP);
        lcd_draw_jpg_zoom(x, y, GRID_IMG_W, GRID_IMG_H, album_imgs[idx]);
        // 显示图片编号
        snprintf(numstr, sizeof(numstr), "%d", idx + 1);
        int text_x = x + GRID_IMG_W / 2 - 8; // 32*32图片宽度减去一半8
        int text_y = y + GRID_IMG_H + 4;
        Display_characterX(text_x, text_y, numstr, 0x00ff00, 1); // 绿色32*32
    }
    draw_bottom_buttons();
}

// 判断触摸点是否在网格图片上，返回图片索引，否则返回-1
static int get_grid_img_idx(int page, int x, int y)
{
    for (int i = 0; i < GRID_PER_PAGE; i++)
    {
        int idx = page * GRID_PER_PAGE + i;
        if (idx >= album_img_count)
            break;
        int row = i / GRID_COLS;
        int col = i % GRID_COLS;
        int gx = GRID_START_X + col * (GRID_IMG_W + GRID_X_GAP);
        int gy = GRID_START_Y + row * (GRID_IMG_H + GRID_Y_GAP);
        if (x >= gx && x < gx + GRID_IMG_W && y >= gy && y < gy + GRID_IMG_H)
            return idx;
    }
    return -1;
}

// 判断滑动方向
enum
{
    SWIPE_NONE,
    SWIPE_LEFT,
    SWIPE_RIGHT
};
static int detect_swipe(int *start_x, int *start_y, int *end_x, int *end_y)
{
    struct input_event ev;
    int sx = -1, sy = -1, ex = -1, ey = -1;
    int pressed = 0;
    while (1)
    {
        if (read(ts_fd, &ev, sizeof(ev)) <= 0)
            continue;
        if (ev.type == 1 && ev.code == 330)
        { // BTN_TOUCH
            if (ev.value == 1)
            { // 按下
                pressed = 1;
                sx = ex;
                sy = ey;
            }
            else if (ev.value == 0 && pressed)
            { // 释放
                *start_x = sx;
                *start_y = sy;
                *end_x = ex;
                *end_y = ey;
                int dx = ex - sx;
                if (abs(dx) > 40)
                    return dx > 0 ? SWIPE_RIGHT : SWIPE_LEFT;
                else
                    return SWIPE_NONE;
            }
        }
        else if (ev.type == 3 && ev.code == 0)
            ex = ev.value * 800 / 1024;
        else if (ev.type == 3 && ev.code == 1)
            ey = ev.value * 480 / 600;
    }
}

// 自动播放（已废弃，使用线程版本）
static void album_autoplay(void)
{
    // 启动线程自动播放
    start_autoplay();
}

// 判断是否在图片区域
static int is_in_img_area(int x, int y)
{
    return (x >= 100 && x < 700 && y >= 60 && y < 420);
}

// 判断是否在主页面滑动区域
static int is_in_main_swipe_area(int x, int y)
{
    return (y >= 340 && y < 440);
}

// 显示单张图片
static int show_single_img(int idx)
{
    while (1)
    {
        // 检查是否在自动播放状态
        pthread_mutex_lock(&autoplay_mutex);
        int is_autoplaying = autoplay_running;
        pthread_mutex_unlock(&autoplay_mutex);
        
        if (!is_autoplaying)
        {
            lcd_clear(0x000000);
            lcd_draw_jpg(0, 0, "/root/jpg_album_t/static/background.jpg");
            lcd_draw_jpg_zoom(100, 60, 600, 360, album_imgs[idx]);
            draw_bottom_buttons();
        }
        
        int x, y;
        get_xy(&x, &y);

        if (is_in_button(&btn_play, x, y))
        {
            // 如果正在自动播放，则停止；否则开始自动播放
            pthread_mutex_lock(&autoplay_mutex);
            if (autoplay_running)
            {
                autoplay_running = 0;
                pthread_mutex_unlock(&autoplay_mutex);
                pthread_join(autoplay_thread, NULL);
                printf("[DEBUG] Autoplay stopped by user\n");
            }
            else
            {
                pthread_mutex_unlock(&autoplay_mutex);
                album_autoplay();
            }
            return 2;
        }
        if (is_in_button(&btn_home, x, y))
        {
            // 停止自动播放
            stop_autoplay();
            return 0;
        }
        if (is_in_button(&btn_back, x, y))
        {
            // 停止自动播放
            stop_autoplay();
            return 2;
        }
        if (is_in_img_area(x, y))
        {
            // 如果正在自动播放，停止它
            pthread_mutex_lock(&autoplay_mutex);
            if (autoplay_running)
            {
                autoplay_running = 0;
                pthread_mutex_unlock(&autoplay_mutex);
                pthread_join(autoplay_thread, NULL);
                printf("[DEBUG] Autoplay stopped by touch\n");
            }
            else
            {
                pthread_mutex_unlock(&autoplay_mutex);
            }
            
            int x0 = x, y0 = y, x1, y1;
            int swipe = detect_swipe(&x0, &y0, &x1, &y1);
            if (swipe == SWIPE_LEFT && idx < album_img_count - 1)
                idx++;
            else if (swipe == SWIPE_RIGHT && idx > 0)
                idx--;
        }
    }
}

// 显示网格相册
static int show_grid_album(void)
{
    int page = 0;
    int total_pages = (album_img_count + GRID_PER_PAGE - 1) / GRID_PER_PAGE;
    while (1)
    {
        draw_grid_page(page);
        int x, y;
        get_xy(&x, &y);

        if (is_in_button(&btn_mic, x, y))
        {
            // 停止自动播放
            stop_autoplay();
            // 返回主界面进行语音识别
            return 2; // 特殊返回值表示需要语音识别
        }
        if (is_in_button(&btn_play, x, y))
        {
            // 启动自动播放
            album_autoplay();
            return 1;
        }
        if (is_in_button(&btn_home, x, y))
        {
            // 停止自动播放
            stop_autoplay();
            return 0;
        }
        if (is_in_button(&btn_back, x, y))
        {
            // 停止自动播放
            stop_autoplay();
            return 0;
        }
        int img_idx = get_grid_img_idx(page, x, y);
        if (img_idx >= 0)
        {
            int ret = show_single_img(img_idx);
            if (ret == 0)
                return 0;
        }
        else if (is_in_main_swipe_area(x, y))
        {
            int x0 = x, y0 = y, x1, y1;
            int swipe = detect_swipe(&x0, &y0, &x1, &y1);
            if (swipe == SWIPE_LEFT && page < total_pages - 1)
                page++;
            else if (swipe == SWIPE_RIGHT && page > 0)
                page--;
        }
    }
}

// 相册应用主函数
int show_album_app(void)
{
    // 扫描相册图片
    scan_album_images();
    int page = 0;
    album_need_redraw = 1;
    current_img_idx = 0;
    while (1)
    {
        // 新增：主线程刷新LCD
        if (album_need_redraw) {
            draw_grid_page(page);
            album_need_redraw = 0;
        }
        // 新增：语音指令联动
        if (strstr(voice_recognition_result, "返回") != NULL) {
            memset(voice_recognition_result, 0, sizeof(voice_recognition_result));
            return 0;
        }
        int ret = show_grid_album();
        if (ret == 1)
        {
            // 自动播放已经在show_grid_album中启动
            // 这里不需要再次调用album_autoplay()
        }
        else if (ret == 0)
        {
            // 确保停止自动播放
            stop_autoplay();
            return 0;
        }
        else if (ret == 2)
        {
            // 确保停止自动播放
            stop_autoplay();
            return 2; // 返回2表示需要语音识别
        }
    }
    return 0;
}
