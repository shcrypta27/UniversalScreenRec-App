TOOLCHAIN ?= $(OO_PS4_TOOLCHAIN)
CC := clang
LD := ld.lld

TARGET_ELF := UniversalScreenRec.elf
TARGET_BIN := eboot.bin
SRCS := src/main.c ../capture/capture_engine.c ../capture/usr_ipc.c
OBJS := $(SRCS:.c=.o)

CFLAGS := --target=x86_64-pc-freebsd12-elf -fPIC -O2 -Wall -Wextra \
          -I$(TOOLCHAIN)/include -I../capture
LDFLAGS := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x \
           --eh-frame-hdr -L$(TOOLCHAIN)/lib \
           $(TOOLCHAIN)/lib/crt1.o -lSceVideoOut -lScePad -lSceSysUtil -lkernel -lc

all: $(TARGET_BIN)

$(TARGET_ELF): $(OBJS)
	$(LD) $(LDFLAGS) -o $(TARGET_ELF) $(OBJS)

$(TARGET_BIN): $(TARGET_ELF)
	$(TOOLCHAIN)/bin/windows/create-fself.exe -in=$(TARGET_ELF) -out=$(TARGET_BIN)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET_ELF) $(TARGET_BIN)
