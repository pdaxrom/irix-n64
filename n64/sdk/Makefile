# Native IRIX make. Run from a writable directory. The SDK stays read-only.
SRC = /sdk
TRI = /usr/src/PR/demos/onetri
IPL3 = $(SRC)/ipl3_compat.z64
CC = /usr/bin/cc
LD = /usr/lib/old_ld
MAKEROM = /usr/sbin/makerom
N64FLAGS = -32 -non_shared -G 0 -mips2
TRIFLAGS = $(N64FLAGS) -O1 -I$(TRI) -DNDEBUG -D_FINALROM -DF3DEX_GBI_2
ULTRA = /usr/lib/libultra_rom.a
CODE = onetri.o dram_stack.o rdp_output.o
DATA = static.o cfb.o rsp_cfb.o

all: bars.z64 tiles.z64 onetri.z64

bars.o: $(SRC)/video.c
	$(CC) $(N64FLAGS) -O0 -DBARS -c -o $@ $(SRC)/video.c

tiles.o: $(SRC)/video.c
	$(CC) $(N64FLAGS) -O0 -c -o $@ $(SRC)/video.c

bars.z64: bars.o $(SRC)/spec $(IPL3)
	$(LD) -r -o codesegment.o bars.o $(ULTRA)
	$(MAKEROM) -r $@ $(SRC)/spec
	dd if=$(IPL3) of=$@ bs=64 skip=1 seek=1 conv=notrunc

tiles.z64: tiles.o $(SRC)/spec $(IPL3)
	$(LD) -r -o codesegment.o tiles.o $(ULTRA)
	$(MAKEROM) -r $@ $(SRC)/spec
	dd if=$(IPL3) of=$@ bs=64 skip=1 seek=1 conv=notrunc

$(CODE) $(DATA): $(TRI)/onetri.h
onetri.o: $(TRI)/onetri.c
	$(CC) $(TRIFLAGS) -c -o $@ $(TRI)/onetri.c
dram_stack.o: $(TRI)/dram_stack.c
	$(CC) $(TRIFLAGS) -c -o $@ $(TRI)/dram_stack.c
rdp_output.o: $(TRI)/rdp_output.c
	$(CC) $(TRIFLAGS) -c -o $@ $(TRI)/rdp_output.c
static.o: $(TRI)/static.c $(TRI)/brick.h
	$(CC) $(TRIFLAGS) -c -o $@ $(TRI)/static.c
cfb.o: $(TRI)/cfb.c
	$(CC) $(TRIFLAGS) -c -o $@ $(TRI)/cfb.c
rsp_cfb.o: $(TRI)/rsp_cfb.c
	$(CC) $(TRIFLAGS) -c -o $@ $(TRI)/rsp_cfb.c

onetri.z64: $(CODE) $(DATA) $(TRI)/spec $(IPL3)
	$(LD) -r -o codesegment.o $(CODE) $(ULTRA)
	$(MAKEROM) -I$(TRI) -r $@ $(TRI)/spec
	dd if=$(IPL3) of=$@ bs=64 skip=1 seek=1 conv=notrunc

clean:
	rm -f hello bars.o tiles.o bars.z64 tiles.z64 demo codesegment.o $(CODE) $(DATA) onetri onetri.z64
