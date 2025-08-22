import socket
import cv2 as cv
import numpy as np
from ultralytics import YOLO

HOST = "0.0.0.0"
PORT_RECV = 50022  # 接收原始JPEG
PORT_SEND = 50024  # 推送YOLO结果

MODEL_PATH = r"S:\UBUNTULIST\JPG_ALBUM_714\ultralytics-8.3.166\models\yolo11n.pt"
model = YOLO(MODEL_PATH)
model.to("cuda")

def handle_yolo_and_send(conn_recv, conn_send):
    buffer = b''
    while True:
        # 1. 收完整JPEG
        while True:
            soi = buffer.find(b'\xff\xd8')
            if soi == -1:
                chunk = conn_recv.recv(65536)
                if not chunk:
                    print("[-] 对端断开")
                    return
                buffer += chunk
                continue
            eoi = buffer.find(b'\xff\xd9', soi)
            if eoi == -1:
                chunk = conn_recv.recv(65536)
                if not chunk:
                    print("[-] 对端断开")
                    return
                buffer += chunk
                continue
            jpg = buffer[soi:eoi + 2]
            buffer = buffer[eoi + 2:]
            break

        # 2. YOLO推理
        img = cv.imdecode(np.frombuffer(jpg, np.uint8), cv.IMREAD_COLOR)
        if img is None:
            print("[WARN] JPEG 解码失败")
            continue
        res = model(img, verbose=False)[0]
        annotated = res.plot()

        # 3. 编码为JPEG
        ret, buf = cv.imencode('.jpg', annotated)
        if not ret:
            print("[WARN] YOLO结果编码失败")
            continue
        jpg_bytes = buf.tobytes()

        # 4. 发送到开发板（帧长+JPEG）
        try:
            conn_send.send(len(jpg_bytes).to_bytes(4, 'big'))
            conn_send.sendall(jpg_bytes)
        except Exception as e:
            print(f"[ERR] 发送失败: {e}")
            break

        # 5. 本地显示（可选）
        cv.imshow("YOLO 实时", annotated)
        if cv.waitKey(1) & 0xFF == 27:
            break

    conn_recv.close()
    conn_send.close()
    cv.destroyAllWindows()

if __name__ == "__main__":
    # 1. 等待开发板推送原始JPEG
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as srv_recv:
        srv_recv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        srv_recv.bind((HOST, PORT_RECV))
        srv_recv.listen(1)
        print(f"[*] 等待开发板推送原始JPEG {HOST}:{PORT_RECV}")
        conn_recv, addr_recv = srv_recv.accept()
        print(f"[+] 已连接（接收原图） {addr_recv}")

        # 2. 等待开发板连接接收YOLO结果
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as srv_send:
            srv_send.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            srv_send.bind((HOST, PORT_SEND))
            srv_send.listen(1)
            print(f"[*] 等待开发板连接接收YOLO结果 {HOST}:{PORT_SEND}")
            conn_send, addr_send = srv_send.accept()
            print(f"[+] 已连接（推送YOLO结果） {addr_send}")

            handle_yolo_and_send(conn_recv, conn_send)