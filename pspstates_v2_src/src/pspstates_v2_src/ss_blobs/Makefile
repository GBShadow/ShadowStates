CC := psp-gcc
AS := psp-as
LD := psp-ld
STRIP := psp-strip
OBJCOPY := psp-objcopy
BIN2C := bin2c

CFLAGS := -std=c99 -O2 -G0 -fno-pic -mno-abicalls -fno-strict-aliasing -ffreestanding -Wall -Wextra

.PHONY: all clean

all: ../ss_save_blob.c ../ss_load_blob.c

../ss_save_blob.c: save_entry.S save_blob.c ../save_processing_data_src/fastlz_compress.c linkfile.l
	$(AS) save_entry.S -o save_entry.o
	$(CC) $(CFLAGS) -c save_blob.c -o save_blob.o
	$(CC) $(CFLAGS) -w -I../save_processing_data_src -c ../save_processing_data_src/fastlz_compress.c -o fastlz_compress.o
	$(LD) -T linkfile.l save_entry.o save_blob.o fastlz_compress.o -o save_blob.elf
	$(STRIP) -s save_blob.elf
	$(OBJCOPY) -O binary save_blob.elf save_blob.bin
	$(BIN2C) save_blob.bin ../ss_save_blob.c ss_save_blob

../ss_load_blob.c: load_entry.S load_blob.c cache_ops.S ../load_processing_data_src/fastlz_decompress.c linkfile.l
	$(AS) load_entry.S -o load_entry.o
	$(CC) $(CFLAGS) -c load_blob.c -o load_blob.o
	$(CC) $(CFLAGS) -w -I../load_processing_data_src -c ../load_processing_data_src/fastlz_decompress.c -o fastlz_decompress.o
	$(AS) cache_ops.S -o cache_ops.o
	$(LD) -T linkfile.l load_entry.o load_blob.o fastlz_decompress.o cache_ops.o -o load_blob.elf
	$(STRIP) -s load_blob.elf
	$(OBJCOPY) -O binary load_blob.elf load_blob.bin
	$(BIN2C) load_blob.bin ../ss_load_blob.c ss_load_blob

clean:
	rm -f *.o *.elf *.bin ../ss_save_blob.c ../ss_load_blob.c
