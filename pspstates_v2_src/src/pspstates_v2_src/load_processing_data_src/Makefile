PSPSDK := $(shell psp-config --pspsdk-path)
INCLUDES := -I$(PSPSDK)/include
CC := psp-gcc
AS := psp-as
LD := psp-ld
STRIP := psp-strip
OBJCOPY := psp-objcopy
BIN2C := bin2c

.PHONY: all clean

all: load_processing_data.c

load_processing_data.c: main.c fastlz_decompress.c extras.S linkfile.l
	$(CC) $(INCLUDES) -W -Wall -G0 -O3 -fno-pic -mno-abicalls -w -S main.c -o main.s
	$(CC) $(INCLUDES) -W -Wall -G0 -O3 -fno-pic -mno-abicalls -w -S fastlz_decompress.c -o fastlz.s
	$(AS) extras.S -o extras.o
	$(AS) fastlz.s -o fastlz.o
	$(AS) main.s -o main.o
	$(LD) -T linkfile.l main.o fastlz.o extras.o -o main.elf
	$(STRIP) -s main.elf
	$(OBJCOPY) -O binary main.elf load_processing_data.bin
	$(BIN2C) load_processing_data.bin load_processing_data.c load_processing_data

clean:
	rm -rf *~ *.o *.s *.elf *.bin load_processing_data.c

