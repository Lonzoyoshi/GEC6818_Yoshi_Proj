with open('src/camera_app.c', 'r', encoding='gbk') as f:
    content = f.read()
with open('src/camera_app.c', 'w', encoding='utf-8') as f:
    f.write(content)
print('src/camera_app.c 已成功转换为UTF-8编码') 