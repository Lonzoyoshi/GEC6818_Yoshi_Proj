#可执行程序
target = bin/main

#头文件路径
LD_FLAG = -I./inc

#库文件路径
LIB_FLAG = -L./lib

#要链接的库
lib = -lmsc -lrt -ldl -lstdc++

#所有.c文件与.o文件
SRC = $(wildcard src/*.c) 
OBJ = $(patsubst %.c,%.o,$(SRC))
MAINC = main.c
MAINO = main.o

#生成可执行程序执行的命令
$(target):$(OBJ) $(MAINO)
	gcc $^ -o $@ $(LD_FLAG) $(LIB_FLAG) $(lib)
	rm -r $(OBJ) $(MAINO)	
	
#生成.o文件执行的命令
%.o:%.c
	gcc -c $< -o $@ $(LD_FLAG) $(LIB_FLAG) $(lib)
	
clean:
	rm -r $(OBJ) $(target)