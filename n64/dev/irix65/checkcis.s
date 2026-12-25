/* void checkcis(double angle, double *out) */
    .text
    .globl checkcis
    .ent checkcis
checkcis:
    .set noreorder
    .cpload $25
    .set reorder
    addiu $29,$29,-48
    sw $31,44($29)
    .cprestore 16
    s.d $f12,24($29)
    sw $6,32($29)
    jal cis
    lw $6,32($29)
    s.d $f0,0($6)
    s.d $f2,8($6)
    addiu $4,$29,24
    jal cis_
    lw $6,32($29)
    s.d $f0,16($6)
    s.d $f2,24($6)
    lw $31,44($29)
    addiu $29,$29,48
    jr $31
    .end checkcis
