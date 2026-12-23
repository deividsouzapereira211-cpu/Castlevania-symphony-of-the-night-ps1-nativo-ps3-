# testa o runtime: espera de vblank, BIOS (memcpy), syscall, GTE (movimentos), pad e desvio para tras
main:
    addiu $sp, $sp, -16
    sw $ra, 12($sp)
    li $s0, 0x80100000
    li $s7, 0x80100400
# 1) espera pelo bit de vblank em I_STAT (precisa sair do laco pelo orcamento de ticks + vblank do host)
    lui $t0, 0x1F80
    ori $t0, $t0, 0x1070
wait1:
    lw $t1, 0($t0)
    andi $t1, $t1, 1
    beq $t1, $zero, wait1
    nop
    sw $zero, 0($t0)
# 2) memcpy pela BIOS A0:2A
    li $t2, 0x11223344
    sw $t2, 0($s0)
    li $t2, 0x55667788
    sw $t2, 4($s0)
    addiu $a0, $s0, 0x100
    move $a1, $s0
    li $a2, 8
    li $t2, 0xA0
    jalr $t2
    addiu $t1, $zero, 0x2A
    lw $v1, 0x104($s0)
    sw $v1, 0($s7)
# 3) syscall: EnterCriticalSection (v0) e ExitCriticalSection
    li $t3, 1
    mtc0 $t3, $12
    li $a0, 1
    syscall
    sw $v0, 4($s7)
    li $a0, 2
    syscall
# 4) GTE: ctc2/cfc2 e mtc2/mfc2
    li $t3, 0x12345678
    ctc2 $t3, $5
    cfc2 $t4, $5
    sw $t4, 8($s7)
    mtc2 $t3, $9
    mfc2 $t5, $9
    sw $t5, 12($s7)
# 5) pad: InitPAD(buf1,34,buf2,34) + StartPAD pela BIOS B0:12 e B0:13, depois espera um vblank
    addiu $a0, $s0, 0x200
    li $a1, 34
    addiu $a2, $s0, 0x240
    li $a3, 34
    li $t2, 0xB0
    jalr $t2
    addiu $t1, $zero, 0x12
    li $t2, 0xB0
    jalr $t2
    addiu $t1, $zero, 0x13
wait2:
    lw $t1, 0($t0)
    andi $t1, $t1, 1
    beq $t1, $zero, wait2
    nop
    lw $t6, 0x200($s0)
    sw $t6, 16($s7)
# fim
    li $t7, 0xC0FFEE
    sw $t7, 20($s7)
    lw $ra, 12($sp)
    addiu $sp, $sp, 16
    jr $ra
    nop
