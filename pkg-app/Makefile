TOOLCHAIN ?= $(OO_PS4_TOOLCHAIN)
CC := clang
LD := ld.lld

TARGET_ELF := UniversalScreenRec.elf
TARGET_BIN := eboot.bin
SRCS := src/main.c ../capture/usr_ipc.c
OBJS := $(SRCS:.c=.o)

ifeq ($(strip $(TOOLCHAIN)),)
$(error Set OO_PS4_TOOLCHAIN or TOOLCHAIN to your OpenOrbis PS4 toolchain directory)
endif

CFLAGS := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -O2 -Wall -Wextra \
          -isysroot $(TOOLCHAIN) -I$(TOOLCHAIN)/include -I../capture
LDFLAGS := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x \
           --eh-frame-hdr -L$(TOOLCHAIN)/lib \
           $(TOOLCHAIN)/lib/crt1.o
LIBS := -lSceVideoOut -lScePad -lSceUserService -lSceSystemService \
        -lSceSysmodule -lSceSysUtil -lSceLibcInternal -lkernel -lc

.PHONY: all clean check-tools
all: $(TARGET_BIN)

check-tools:
	@test -x "$(TOOLCHAIN)/bin/linux/create-fself" || { echo "Missing Linux create-fself in $(TOOLCHAIN)/bin/linux"; exit 1; }
	@test -f "$(TOOLCHAIN)/link.x" || { echo "Missing link.x in $(TOOLCHAIN)"; exit 1; }

$(TARGET_ELF): $(OBJS) | check-tools
	$(LD) $(LDFLAGS) -o $@ $(OBJS) $(LIBS)

$(TARGET_BIN): $(TARGET_ELF)
	"$(TOOLCHAIN)/bin/linux/create-fself" -in=$< -out=$@

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET_ELF) $(TARGET_BIN)
