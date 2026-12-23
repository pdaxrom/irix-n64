# Native IRIX make, with all output in the working directory.
SRC = /sdk
CC = /usr/bin/cc
CFLAGS = -32 -mips2 -old_ld
OPT = -O0

hello: $(SRC)/hello.c
	$(CC) $(CFLAGS) -v $(OPT) -o $@ $(SRC)/hello.c

echo: $(SRC)/echo.c
	$(CC) $(CFLAGS) -O1 -o $@ $(SRC)/echo.c
