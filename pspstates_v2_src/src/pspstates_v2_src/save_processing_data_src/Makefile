PSPSDK := $(shell psp-config --pspsdk-path)
INCLUDES := -I$(PSPSDK)/include
CC := psp-gcc
AS := psp-as
LD := psp-ld
STRIP := psp-strip
OBJCOPY := psp-objcopy
BIN2C := bin2c

.PHONY: all clean

all: save_processing_data.c

save_processing_data.c: main.c fastlz_compress.c linkfile.l
	$(CC) $(INCLUDES) -W -Wall -G0 -O3 -fno-pic -mno-abicalls -w -S main.c -o main.s
	$(CC) $(INCLUDES) -W -Wall -G0 -O3 -fno-pic -mno-abicalls -w -S fastlz_compress.c -o fastlz.s
	$(AS) fastlz.s -o fastlz.o
	$(AS) main.s -o main.o
	$(LD) -T linkfile.l main.o fastlz.o -o main.elf
	$(STRIP) -s main.elf
	$(OBJCOPY) -O binary main.elf save_processing_data.bin
	$(BIN2C) save_processing_data.bin save_processing_data.c save_processing_data

clean:
	rm -rf *~ *.o *.s *.elf *.bin save_processing_data.c

