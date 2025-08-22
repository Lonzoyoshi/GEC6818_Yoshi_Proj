#include <stdio.h>
#include "iat.h"
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>

#define MAX_CLIENTS 5
#define BUFFER_SIZE 4096
#define PORT 50021

int sockfd = -1;
int connfd = -1;
volatile int running = 1;

// 信号处理函数
void signal_handler(int sig) {
    printf("\n收到退出信号，正在关闭服务器...\n");
    running = 0;
    if (connfd >= 0) {
        close(connfd);
        connfd = -1;
    }
    if (sockfd >= 0) {
        close(sockfd);
        sockfd = -1;
    }
}

// 检查连接是否有效
int is_connection_valid(int fd) {
    if (fd < 0) return 0;
    
    char test_msg[] = "";
    int ret = send(fd, test_msg, 0, MSG_NOSIGNAL);
    if (ret < 0 && (errno == EPIPE || errno == ECONNRESET)) {
        return 0;
    }
    return 1;
}

// 安全发送数据
int safe_send(int fd, const char* data, size_t len) {
    if (!is_connection_valid(fd)) {
        printf("连接已断开\n");
        return -1;
    }
    
    size_t total_sent = 0;
    while (total_sent < len) {
        ssize_t sent = send(fd, data + total_sent, len - total_sent, MSG_NOSIGNAL);
        if (sent < 0) {
            if (errno == EINTR) continue;
            printf("发送数据失败: %s\n", strerror(errno));
            return -1;
        }
        total_sent += sent;
    }
    return 0;
}

// 安全接收数据
int safe_recv(int fd, char* buffer, size_t len) {
    if (!is_connection_valid(fd)) {
        printf("连接已断开\n");
        return -1;
    }
    if (!running) return -1;
    ssize_t received = recv(fd, buffer, len, 0);
    if (!running) return -1;
    if (received < 0) {
        printf("接收数据失败: %s\n", strerror(errno));
        return -1;
    } else if (received == 0) {
        printf("客户端断开连接\n");
        return -1;
    }
    return received;
}

//网络初始化
int tcp_init(void)
{
    // 设置信号处理
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    //1.创建TCP套接字
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("创建socket失败");
        return -1;
    }

    // 设置socket选项，允许地址重用
    int opt = 1;
    if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("设置socket选项失败");
        close(sockfd);
        return -1;
    }

    //2.准备服务器的地址
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY); // 自动获取本机IP
    addr.sin_port = htons(PORT); // 端口号PORT

    //2.将套接字与IP和端口绑定
    if (bind(sockfd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("绑定端口失败");
        close(sockfd);
        return -1;
    }

    //3.将sockfd设置为被动监听套接字
    if (listen(sockfd, MAX_CLIENTS) < 0) {
        perror("监听失败");
        close(sockfd);
        return -1;
    }

    printf("服务器启动成功，监听端口 %d\n", PORT);
    printf("等待客户端的连接...\n");
    
    return 0;
}

// 接受客户端连接
int accept_client(void) {
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);
    
    if (!running) return -1;
    connfd = accept(sockfd, (struct sockaddr *)&client_addr, &client_len);
    if (!running) return -1;
    if (connfd < 0) {
        if (!running) return -1;
        perror("接受连接失败");
        return -1;
    }
    
    char client_ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
    printf("客户端 %s:%d 连接成功\n", client_ip, ntohs(client_addr.sin_port));
    
    // 回复客户端连接成功
    const char* welcome_msg = "连接成功，可以开始语音识别";
    if (safe_send(connfd, welcome_msg, strlen(welcome_msg)) < 0) {
        close(connfd);
        connfd = -1;
        return -1;
    }
    
    return 0;
}

//关闭网络连接
void tcp_close(void)
{
    printf("关闭网络连接\n");
    if (connfd >= 0) {
        close(connfd);
        connfd = -1;
    }
    if (sockfd >= 0) {
        close(sockfd);
        sockfd = -1;
    }
}

//语音识别初始化
int asr_init(void)
{
    /* 语音识别用户登录 */
    int ret = MSPLogin(NULL, NULL, LOGIN_PARAMS); //第一个参数是用户名，第二个参数是密码，均传NULL即可，第三个参数是登录参数    
    if (MSP_SUCCESS != ret)
    {
        printf("MSPLogin failed , Error code %d.\n", ret);
        MSPLogout();//登录失败，退出登录
        return -1;
    }
    printf("语音识别初始化成功\n");
    return 0;
}

// 处理语音识别请求
int handle_recognition_request(void) {
    char recvbuf[BUFFER_SIZE];
    memset(recvbuf, 0, sizeof(recvbuf));
    
    printf("等待客户端指令...\n");
    int recv_len = safe_recv(connfd, recvbuf, sizeof(recvbuf) - 1);
    if (recv_len < 0) {
        return -1;
    }
    
    recvbuf[recv_len] = '\0';
    printf("收到客户端指令: %s\n", recvbuf);
    
    if (strcmp(recvbuf, "录音完成") == 0) {
        // 开始识别
        memset(rec_result, 0, BUFFER_SIZE);
        printf("开始语音识别...\n");
        run_iat("../data/wav/1.wav", SESSION_BEGIN_PARAMS);
        printf("识别结果: %s\n", rec_result);
        
        // 发送识别结果
        if (strlen(rec_result) == 0) {
            const char* error_msg = "识别失败，请重试";
            if (safe_send(connfd, error_msg, strlen(error_msg)) < 0) {
                return -1;
            }
        } else {
            // 发送识别结果
            if (safe_send(connfd, rec_result, strlen(rec_result)) < 0) {
                return -1;
            }
        }
        printf("识别结果已发送\n");
        
        // 判断是否退出程序
        if (strstr(rec_result, "再见") != NULL || strstr(rec_result, "退出") != NULL) {
            printf("收到退出指令\n");
            return 1; // 退出标志
        }
    } else if (strcmp(recvbuf, "ping") == 0) {
        // 心跳检测
        const char* pong_msg = "pong";
        if (safe_send(connfd, pong_msg, strlen(pong_msg)) < 0) {
            return -1;
        }
        printf("响应心跳检测\n");
    } else {
        const char* error_msg = "未知指令";
        if (safe_send(connfd, error_msg, strlen(error_msg)) < 0) {
            return -1;
        }
    }
    
    return 0;
}

//主界面
int main(void)
{
    printf("=== 语音识别服务器 ===\n");
    
    //初始化语音识别
    if (asr_init() < 0) {
        printf("语音识别初始化失败\n");
        return -1;
    }
    
    //初始化网络
    if (tcp_init() < 0) {
        printf("网络初始化失败\n");
        MSPLogout();
        return -1;
    }
    
    // 主循环
    while (running) {
        // 接受客户端连接
        if (connfd < 0) {
            if (accept_client() < 0) {
                if (running) {
                    printf("等待新连接...\n");
                    sleep(1);
                }
                continue;
            }
        }
        
        // 处理客户端请求
        int result = handle_recognition_request();
        if (result < 0) {
            printf("客户端连接异常，等待新连接\n");
            close(connfd);
            connfd = -1;
        } else if (result == 1) {
            printf("收到退出指令，准备关闭服务器\n");
            break;
        }
    }

    //关闭连接
    tcp_close();
    MSPLogout(); //退出登录
    printf("服务器已关闭\n");
    return 0;
}
