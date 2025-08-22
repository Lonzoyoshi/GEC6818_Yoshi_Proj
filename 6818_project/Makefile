target = bin/main
LD_FLAG = -I./inc
LIB_FLAG = -L./lib
lib = -ljpeg -lfont -lpthread -lapi_v4l2_arm1

SRC = main.c $(wildcard src/*.c)
OBJ = $(patsubst %.c,%.o,$(SRC))

$(target): $(OBJ)
	arm-linux-gnueabi-gcc $^ -o $@ $(LD_FLAG) $(LIB_FLAG) $(lib)

%.o: %.c
	arm-linux-gnueabi-gcc -c $< -o $@ $(LD_FLAG) $(LIB_FLAG) $(lib)

.PHONY: clean
clean:
	rm -f src/*.o $(target) 