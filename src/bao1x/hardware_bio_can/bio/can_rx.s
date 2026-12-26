# BIO CAN receiver, core 1.
    addi  x3, x19, 0
    addi  x4, x19, 0
    addi  x5, x19, 0
    addi  x26, x4, 0
    sw    x0, 1984(x0)
idle:
    slli  x12, x5, 3
    sub   x12, x12, x5
idle0:
    addi  x6, x31, 0
idle1:
    addi  x15, x21, 0
    and   x15, x15, x3
    beq   x15, x0, idle0
    addi  x15, x31, 0
    sub   x15, x15, x6
    sub   x15, x15, x12
    slli  x15, x15, 2
    blt   x15, x0, idle1
hunt:
    addi  x15, x21, 0
    and   x15, x15, x3
    bne   x15, x0, hunt
    addi  x6, x31, 0
    srli  x15, x5, 2
    sub   x6, x6, x15
    jal   x1, raw
    bne   x8, x0, idle
    addi  x9, x0, 0
    addi  x10, x0, 0
    addi  x11, x0, 1
    addi  x12, x0, 0
    addi  x7, x0, 18
    jal   x14, field
    addi  x13, x12, 0
    andi  x15, x13, 32
    bne   x15, x0, idle
    sw    x0, 2016(x0)
    sw    x0, 2020(x0)
    andi  x15, x13, 64
    bne   x15, x0, crc
    andi  x7, x13, 15
    addi  x15, x0, 9
    bltu  x7, x15, len
    addi  x7, x0, 8
len:
    sw    x7, 2024(x0)
    beq   x7, x0, crc
    addi  x15, x0, 5
    bltu  x7, x15, c1
    addi  x7, x0, 4
c1:
    slli  x7, x7, 3
    addi  x12, x0, 0
    jal   x14, field
    lw    x7, 2024(x0)
    addi  x15, x0, 5
    bltu  x7, x15, c2
    addi  x7, x0, 4
c2:
    slli  x7, x7, 3
    addi  x15, x0, 32
    sub   x15, x15, x7
    sll   x12, x12, x15
    sw    x12, 2016(x0)
    lw    x7, 2024(x0)
    addi  x15, x0, 5
    bltu  x7, x15, crc
    addi  x7, x7, -4
    sw    x7, 2028(x0)
    slli  x7, x7, 3
    addi  x12, x0, 0
    jal   x14, field
    lw    x7, 2028(x0)
    slli  x7, x7, 3
    addi  x15, x0, 32
    sub   x15, x15, x7
    sll   x12, x12, x15
    sw    x12, 2020(x0)
crc:
    addi  x12, x0, 0
    addi  x7, x0, 15
    jal   x14, field
    slli  x15, x9, 17
    bne   x15, x0, eflag
    addi  x15, x0, 5
    bne   x11, x15, delim
    jal   x1, raw
    addi  x0, x0, 0
delim:
    jal   x1, raw
    beq   x8, x0, eflag
    addi  x15, x30, 0
    andi  x15, x15, 1
    bne   x15, x0, idle
    lw    x15, 1984(x0)
    beq   x15, x0, good
    addi  x15, x15, -1
    sw    x15, 1984(x0)
good:
    srli  x15, x5, 2
    add   x6, x6, x15
    jal   x1, until
    addi  x21, x0, 0
    add   x6, x6, x5
    jal   x1, until
    addi  x21, x4, 0
    addi  x18, x13, 0
    lw    x15, 2016(x0)
    addi  x18, x15, 0
    lw    x15, 2020(x0)
    addi  x18, x15, 0
    jal   x0, idle
    addi  x0, x0, 0
field:
    jal   x2, bit
    slli  x12, x12, 1
    or    x12, x12, x8
    addi  x7, x7, -1
    bne   x7, x0, field
    jalr  x0, 0(x14)
bit:
    addi  x15, x0, 5
    bne   x11, x15, bit1
    jal   x1, raw
    beq   x8, x10, eflag
    addi  x10, x8, 0
    addi  x11, x0, 1
bit1:
    jal   x1, raw
    beq   x8, x10, bit2
    addi  x11, x0, 0
bit2:
    addi  x11, x11, 1
    addi  x10, x8, 0
    srli  x15, x9, 14
    xor   x15, x15, x8
    andi  x15, x15, 1
    slli  x9, x9, 1
    beq   x15, x0, bit3
    lui   x15, 4
    addi  x15, x15, 1433
    xor   x9, x9, x15
bit3:
    jalr  x0, 0(x2)
raw:
    add   x6, x6, x5
raw1:
    addi  x15, x31, 0
    sub   x15, x15, x6
    slli  x15, x15, 2
    blt   x15, x0, raw1
    addi  x8, x21, 0
    and   x8, x8, x3
    sltu  x8, x0, x8
    jalr  x0, 0(x1)
until:
    addi  x15, x31, 0
    sub   x15, x15, x6
    slli  x15, x15, 2
    blt   x15, x0, until
    jalr  x0, 0(x1)
eflag:
    addi  x15, x30, 0
    andi  x15, x15, 1
    bne   x15, x0, idle
    lw    x15, 1984(x0)
    addi  x7, x0, 128
    bgeu  x15, x7, idle
    addi  x15, x15, 8
    sw    x15, 1984(x0)
    addi  x21, x0, 0
    addi  x6, x31, 0
    slli  x15, x5, 1
    add   x6, x6, x15
    slli  x15, x5, 2
    add   x6, x6, x15
    jal   x1, until
    addi  x21, x4, 0
    jal   x0, idle
