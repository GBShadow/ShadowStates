	.set noreorder
	.section .text.start
	.global SsBlobEntry
	.ent SsBlobEntry
SsBlobEntry:
	lui   $sp, 0x8B7D
	ori   $sp, $sp, 0xF000
	jal   ss_load_restore
	nop
	lui   $t0, 0x8B7D
	ori   $t0, $t0, 0xFF00
	lw    $t1, 0x1C($t0)
	li    $t2, 0xCAFEBABE
	bne   $t1, $t2, 1f
	nop
	lw    $a0, 0x10($t0)
	lw    $a1, 0x14($t0)
	lw    $ra, 0x18($t0)
	lw    $t9, 0x0C($t0)
	jr    $t9
	nop
1:
	b     1b
	nop
	.end SsBlobEntry
