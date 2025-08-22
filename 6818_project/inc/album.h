#pragma once
#include <pthread.h>

typedef struct
{
    int x, y, w, h;
    const char *img;
} Button;

extern Button btn_play, btn_home, btn_back;
extern char **album_imgs;
extern int album_img_count;

// 线程相关变量
extern pthread_t autoplay_thread;
extern int autoplay_running;
extern pthread_mutex_t autoplay_mutex;

int show_album_app(void);
void start_autoplay(void);
void stop_autoplay(void); 