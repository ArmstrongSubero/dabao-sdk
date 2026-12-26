# BIO CAN transmitter, core 0.
    addi  x4, x16, 0
    addi  x5, x16, 0
    addi  x26, x4, 0
    addi  x21, x4, 0
    addi  x24, x4, 0
frame:
    addi  x12, x16, 0
    addi  x13, x16, 0
    addi  x14, x16, 0
idle:
    addi  x7, x0, 44
idle1:
    addi  x20, x0, 0
    addi  x15, x21, 0
    and   x15, x15, x5
    beq   x15, x0, idle
    addi  x7, x7, -1
    bne   x7, x0, idle1
    addi  x28, x0, 1
    addi  x9, x0, 0
    addi  x10, x0, 2
    addi  x11, x0, 0
    addi  x6, x14, 0
    addi  x7, x0, 19
    jal   x3, field
    andi  x14, x14, 15
    beq   x14, x0, crc
    addi  x7, x14, 0
    addi  x15, x0, 5
    bltu  x7, x15, d1
    addi  x7, x0, 4
d1:
    sub   x14, x14, x7
    slli  x7, x7, 3
    addi  x6, x12, 0
    jal   x3, field
    beq   x14, x0, crc
    slli  x7, x14, 3
    addi  x6, x13, 0
    jal   x3, field
crc:
    slli  x6, x9, 17
    addi  x7, x0, 15
    jal   x3, field
    addi  x8, x0, 1
    jal   x1, emit
    bne   x15, x8, err
    jal   x1, emit
    addi  x29, x0, 1
    addi  x17, x15, 0
    jal   x0, frame
field:
    srli  x8, x6, 31
    slli  x6, x6, 1
    jal   x2, sbit
    addi  x7, x7, -1
    bne   x7, x0, field
    jalr  x0, 0(x3)
sbit:
    srli  x15, x9, 14
    xor   x15, x15, x8
    andi  x15, x15, 1
    slli  x9, x9, 1
    beq   x15, x0, sbit1
    lui   x15, 4
    addi  x15, x15, 1433
    xor   x9, x9, x15
sbit1:
    jal   x1, emit
    bne   x15, x8, err
    beq   x8, x10, same
    addi  x11, x0, 0
same:
    addi  x11, x11, 1
    addi  x10, x8, 0
    addi  x15, x0, 5
    bne   x11, x15, sbit2
    xori  x8, x8, 1
    jal   x1, emit
    bne   x15, x8, err
    addi  x10, x8, 0
    addi  x11, x0, 1
sbit2:
    jalr  x0, 0(x2)
    addi  x0, x0, 0
emit:
    sub   x15, x0, x8
    and   x15, x15, x4
    addi  x20, x0, 0
    addi  x21, x15, 0
    addi  x20, x0, 0
    addi  x20, x0, 0
    addi  x20, x0, 0
    addi  x15, x21, 0
    and   x15, x15, x5
    sltu  x15, x0, x15
    jalr  x0, 0(x1)
err:
    addi  x21, x4, 0
    addi  x29, x0, 1
    addi  x15, x0, 3
    sub   x15, x15, x8
    addi  x17, x15, 0
    jal   x0, frame
