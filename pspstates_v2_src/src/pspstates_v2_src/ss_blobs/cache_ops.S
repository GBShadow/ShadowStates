	.set noreorder

# Writeback + invalidate D-cache (Allegrex CP0 Config1 geometry).
.global ss_blob_dcache_wbinv_all
.ent ss_blob_dcache_wbinv_all
ss_blob_dcache_wbinv_all:
	.word 0x40088000        # mfc0 $t0, $16 (Config)
	li $t1, 2048
	ext $t0, $t0, 6, 3
	sllv $t1, $t1, $t0
	move $t0, $zero
1:
	cache 0x10, 0($t0)
	.word 0x400AE000        # mfc0 $t2, $28 (TagLo)
	.word 0x400BE800        # mfc0 $t3, $29 (TagHi)
	ext $t4, $t2, 20, 1
	beqz $t4, 2f
	ext $t4, $t3, 20, 1
	sll $t2, $t2, 13
	or $t2, $t2, $t0
	cache 0x1A, 0($t2)
2:
	beqz $t4, 3f
	sll $t3, $t3, 13
	or $t3, $t3, $t0
	cache 0x1A, 0($t3)
3:
	addiu $t0, $t0, 64
	bne $t0, $t1, 1b
	nop
	jr $ra
	sync
.end ss_blob_dcache_wbinv_all

# Invalidate I-cache (Allegrex CP0 Config1 geometry).
.global ss_blob_icache_inv_all
.ent ss_blob_icache_inv_all
ss_blob_icache_inv_all:
	.word 0x40088000        # mfc0 $t0, $16 (Config)
	li $t1, 4096
	ext $t0, $t0, 9, 3
	sllv $t1, $t1, $t0
	.word 0x4080E000        # mtc0 $zero, $28
	.word 0x4080E800        # mtc0 $zero, $29
	move $t0, $zero
1:
	cache 0x1, 0($t0)
	cache 0x3, 0($t0)
	addiu $t0, $t0, 64
	bne $t0, $t1, 1b
	nop
	jr $ra
	nop
.end ss_blob_icache_inv_all
