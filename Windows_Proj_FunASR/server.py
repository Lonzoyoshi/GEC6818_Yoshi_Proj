#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
TCP 接收完整 WAV → 保存 → FunASR → 回传文本
协议：连接后立刻开始接收整个 1.wav，客户端发完即关闭写端
"""
import os
import socket
import threading
import signal
import sys

from funasr import AutoModel
from funasr.utils.postprocess_utils import rich_transcription_postprocess

# ---------------- 全局变量 ----------------
HOST = "169.254.10.23"
PORT = 50021
WAV_FILE = r"M:\A_DeepLearning\FunASR\1.wav"
os.makedirs(os.path.dirname(WAV_FILE), exist_ok=True)

MODEL_DIR = r"models/iic/speech_paraformer-large-vad-punc_asr_nat-zh-cn-16k-common-vocab8404-pytorch"
asr_model = AutoModel(model=MODEL_DIR, device="cuda:0",disable_update=True)

# ---------------- 工具函数 ----------------
def asr_once(path: str) -> str:
    try:
        res = asr_model.generate(input=path, language="zh-cn", use_itn=True)
        return rich_transcription_postprocess(res[0]["text"])
    except Exception as e:
        return f"识别失败：{e}"

# test_server.py（修复 10038）
def handle_client(conn, addr):
    print(f"[+] {addr} 已连接")
    try:
        with open(WAV_FILE, "wb") as f:
            while True:
                chunk = conn.recv(8192)
                if not chunk:
                    break
                f.write(chunk)
        print("[>] 音频接收完成，开始识别...")
        text = asr_once(WAV_FILE)
        print(f"[>] 识别内容: {text}")
        conn.sendall(text.encode("utf-8"))
        print(f"[<] 回传：{text}")
    except Exception as e:
        print("[-] 异常：", e)
    finally:
        try:
            conn.close()
        except OSError:
            pass
        print(f"[-] {addr} 已断开")

# ---------------- 主函数 --------------------
def main():
    def sig_handler(signum, _):
        print("\n收到 Ctrl-C，退出...")
        sys.exit(0)
    signal.signal(signal.SIGINT, sig_handler)

    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as srv:
        srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        srv.bind((HOST, PORT))
        srv.listen(5)
        print(f"[*] 服务器已启动 {HOST}:{PORT}")
        while True:
            conn, addr = srv.accept()
            threading.Thread(target=handle_client, args=(conn, addr), daemon=True).start()

if __name__ == "__main__":
    main()