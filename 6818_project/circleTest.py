import socket, cv2, numpy as np

HOST = '0.0.0.0'
PORT = 50022

sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
sock.bind((HOST, PORT))
sock.listen(1)
print('Waiting for connection...')
conn, addr = sock.accept()
print('Connected by', addr)

stream = conn.makefile('rb')   # 方便按字节读取
buffer = b''

try:
    while True:
        # 1. 找帧头
        while b'\xff\xd8' not in buffer:
            chunk = stream.read(65536)
            if not chunk:
                raise IOError('socket closed')
            buffer += chunk

        soi = buffer.index(b'\xff\xd8')

        # 2. 找帧尾
        while b'\xff\xd9' not in buffer[soi:]:
            chunk = stream.read(65536)
            if not chunk:
                raise IOError('socket closed')
            buffer += chunk

        eoi = buffer.index(b'\xff\xd9', soi) + 2

        # 3. 提取完整 JPEG
        jpg = buffer[soi:eoi]
        buffer = buffer[eoi:]          # 剩余留给下一帧
        print('Frame size:', len(jpg))  # 调试用

        img = cv2.imdecode(np.frombuffer(jpg, dtype=np.uint8), cv2.IMREAD_COLOR)
        if img is not None:
            cv2.imshow('MJPEG', img)
        if cv2.waitKey(1) == 27:       # ESC 退出
            break
finally:
    conn.close()
    sock.close()
    cv2.destroyAllWindows()