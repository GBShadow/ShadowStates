	.set noreorder
	.section .text.start
	.global SsBlobEntry
	.ent SsBlobEntry
SsBlobEntry:
	addiu $sp, $sp, -16
	sw    $ra, 0($sp)
	sw    $s0, 4($sp)
	move  $s0, $sp
	lui   $sp, 0x8B7D
	ori   $sp, $sp, 0xF000
	jal   ss_save_main
	nop
	move  $sp, $s0
	lw    $s0, 4($sp)
	lw    $ra, 0($sp)
	addiu $sp, $sp, 16
	jr    $ra
	nop
	.end SsBlobEntry
