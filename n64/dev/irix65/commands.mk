# Additional commands formerly installed from Foundation.
$(T)/csh: $(patsubst $(C)/csh/%.c,$(B)/csh/%.o,$(filter-out $(C)/csh/libc.c,$(wildcard $(C)/csh/*.c)))
$(B)/csh/%.o: EXTRA := -D_BSD_COMPAT -common -I$(C)/csh
$(patsubst $(C)/csh/%.c,$(B)/csh/%.o,$(wildcard $(C)/csh/*.c)): $(D)/include/msgs/uxsgicsh.h
$(T)/ex: $(patsubst $(C)/vi/port/%.c,$(B)/vi/port/%.o,$(wildcard $(C)/vi/port/ex_*.c)) \
         $(addprefix $(B)/vi/port/,ex.o printf.o textmem.o)
$(B)/vi/port/%.o: EXTRA := -DCRYPT -DUSG -DSTDIO -DTABS=8 -DSINGLE -DVMUNIX \
                           -D_BSD_SIGNALS -D_OLD_TERMIOS -common -I$(C)/vi/port
$(T)/more: $(patsubst $(C)/more/%.c,$(B)/more/%.o,$(wildcard $(C)/more/*.c))
$(B)/more/%.o: EXTRA := -D_BSD_COMPAT -I$(C)/more
$(T)/passwd: $(B)/passwd/passwd.o $(B)/libcmd/src/deflt.o $(B)/libiaf/src/ia.o
$(T)/tput: $(GEN)/tput.o
$(T)/gzip: $(addprefix $(B)/gzip/,gzip.o zip.o deflate.o trees.o bits.o unzip.o inflate.o \
           util.o crypt.o lzw.o unlzw.o unpack.o unlzh.o getopt.o)
$(B)/gzip/%.o: EXTRA := -DSTDC_HEADERS=1 -DHAVE_UNISTD_H=1 -DDIRENT=1
$(T)/ftpd: $(addprefix $(B)/bsd/ftpd/,ftpd.o popen.o uio.o ftpcmd.o vers.o) $(B)/libiaf/src/ia.o
$(B)/bsd/ftpd/%.o: EXTRA := -signed -D_BSD_SIGNALS -Dvfork=fork -I$(C)/bsd/ftpd
$(B)/bsd/ftpd/vers.c: $(C)/bsd/ftpd/newvers.sh
	@mkdir -p $(@D)
	cd $(@D) && sh $(abspath $<)
$(T)/ex $(T)/csh $(T)/more $(T)/tput: $(LIB)/libcurses.so
$(T)/ftpd $(T)/ex $(T)/passwd: $(LIB)/libcrypt.so

# Keep flex's buffered input separate from the list of -f files. The
# original scanner used private AT&T lex variables for both.
AWK := $(B)/awk
$(AWK)/.sources: $(P)/awk.patch $(addprefix $(C)/awk/,awk.lx.l maketab.c main.c)
	@mkdir -p $(@D)
	install -m 644 $(filter-out %.patch,$^) $(@D)
	git apply --directory=$(@D) --whitespace=error $(P)/awk.patch
	@touch $@
$(AWK)/y.tab.h: $(C)/awk/awk.g.y
	@mkdir -p $(@D)
	cd $(@D) && byacc -d $(abspath $<)
$(AWK)/y.tab.c: $(AWK)/y.tab.h
$(AWK)/lex.c: $(AWK)/.sources
	flex -l -8 -o $@ $(AWK)/awk.lx.l
$(AWK)/proctab.c: $(AWK)/.sources $(AWK)/y.tab.h $(C)/awk/awk.h
	@mkdir -p $(AWK)/host
	@echo '#include <stdlib.h>' > $(AWK)/host/malloc.h
	$(CC) -std=gnu89 -I$(AWK)/host -I$(AWK) -I$(C)/awk $(AWK)/maketab.c -o $(AWK)/maketab
	cd $(@D) && ./maketab > proctab.c
AWKOBJ := $(addprefix $(AWK)/,b.o lib.o main.o parse.o run.o tran.o lex.o y.tab.o proctab.o)
$(AWKOBJ): $(AWK)/y.tab.h $(C)/awk/awk.h
$(AWKOBJ): EXTRA := -I$(AWK) -I$(C)/awk -common
$(AWK)/lib.o: EXTRA += -Dinput=awkinput
$(AWK)/main.o: $(AWK)/.sources $(P)/commands.mk | setup
	$(ICC) $(ICCFLAGS) $(EXTRA) -c $(AWK)/main.c -o $@
$(T)/nawk: $(AWKOBJ) $(LM)
