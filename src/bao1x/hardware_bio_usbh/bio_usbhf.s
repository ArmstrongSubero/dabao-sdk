# bio_usbhf.s: full speed USB host port on one BIO core
#
# Quantum is one bit. The core sends line patterns and brings back raw
# samples, the CPU does the rest.
# D+ and D- are neighbouring pins, the lower one 16 or below.
#
# FIFO 3 takes commands and gives results.
#   event 21  command ready
#   event 22  send start of frame
#   event 23  result ready
#
# Command, bits 31:24
#   0 transaction  7:0 words in packet 1, 15:8 words in packet 2,
#                  22 expect an answer, 23 ACK a DATA answer
#   1 bus reset
#   2 line state
#   3 store a pattern  7:0 words, 8 which (0 start of frame, 1 ACK)
#
# Result
#   9:0       sample words that follow
#   13:12     line state, D+ and D-
#   0x8000    line state answer
#   0x10000   nothing came
#   0x20000   ACK sent
#   0x40000   reset done
#   0x100000  last word holds five samples
#   0x200000  end of packet seen
#
# Word k has its samples at clock 130k-11 (0 for the first word), 130k+12,
# +24, +36, +48, +68, +80 and +92, newest in the low bits.
#
# RAM
#   0x000  code
#   0x500  send buffer, 160 words
#   0x780  start of frame pattern
#   0x7A0  ACK pattern
#   0x7C0  variables
#   0x800  samples, 512 words
.option norvc
    addi x1,  x19, 0            # D+ mask, which is J
    addi x2,  x19, 0            # D- mask
    or   x3,  x1, x2
    slli x5,  x3, 2
    or   x5,  x5, x3            # the last two samples
    addi x26, x3, 0
    addi x25, x3, 0
    lui  x10, 0x2AC
    addi x10, x10, -1664        # 700000 cycles, times four
    addi x11, x31, 0
idle:
    addi x20, x0, 0
    addi x6,  x30, 0
    srli x7,  x6, 21
    andi x7,  x7, 1
    bne  x7,  x0, command
    srli x7,  x6, 22
    andi x7,  x7, 1
    beq  x7,  x0, no_sof
    sub  x7,  x31, x11
    slli x7,  x7, 2
    bltu x7,  x10, idle
    lui  x6,  0xAB
    addi x6,  x6, -416          # 700000
    add  x11, x11, x6
    addi x13, x0, 0x780
    jal  x14, tx_pattern
    beq  x0,  x0, idle
no_sof:
    addi x11, x31, 0
    beq  x0,  x0, idle

command:
    lui  x7,  0x200
    addi x29, x7, 0             # take the command
    addi x6,  x19, 0
    sw   x6,  0x7C0(x0)
    addi x12, x0, 0
    srli x7,  x6, 24
    addi x7,  x7, -1
    beq  x7,  x0, bus_reset
    addi x7,  x7, -1
    beq  x7,  x0, line_state
    addi x7,  x7, -1
    beq  x7,  x0, set_pattern
    andi x15, x6, 0xFF          # words in packet 1
    srli x7,  x6, 8
    andi x7,  x7, 0xFF          # words in packet 2
    sw   x7,  0x7CC(x0)
    add  x9,  x15, x7
    addi x13, x0, 0x500
load:
    beq  x9,  x0, loaded
    addi x8,  x19, 0
    sw   x8,  0(x13)
    addi x13, x13, 4
    addi x9,  x9, -1
    beq  x0,  x0, load
loaded:
    addi x13, x0, 0x500
    beq  x15, x0, no_tx1
    jal  x14, tx_words
no_tx1:
    lw   x15, 0x7CC(x0)
    beq  x15, x0, no_tx2
    addi x0,  x0, 0
    jal  x14, tx_words
no_tx2:
    lw   x6,  0x7C0(x0)
    srli x7,  x6, 22
    andi x7,  x7, 1
    beq  x7,  x0, result

# receive
    addi x15, x0, 90            # about 29 bit times for the answer to start
rx_wait:
    and  x7,  x21, x3
    bne  x7,  x1, rx_go
    addi x15, x15, -1
    bne  x15, x0, rx_wait
    lui  x12, 0x10
    beq  x0,  x0, result
rx_go:
    addi x13, x0, 0x400
    add  x13, x13, x13          # samples go to 0x800
    lui  x12, 0x1               # and stop at 0x1000
    addi x9,  x0, 0
    addi x8,  x0, 0
    and  x7,  x21, x3
    slli x8,  x8, 2
    or   x8,  x8, x7
w_top:
    and  x7,  x21, x3
    slli x8,  x8, 2
    or   x8,  x8, x7
    and  x7,  x21, x3
    slli x8,  x8, 2
    or   x8,  x8, x7
    and  x7,  x21, x3
    slli x8,  x8, 2
    or   x8,  x8, x7
    and  x7,  x21, x3
    slli x8,  x8, 2
    or   x8,  x8, x7
    and  x6,  x8, x5
    beq  x6,  x0, eop_short
    and  x7,  x21, x3
    slli x8,  x8, 2
    or   x8,  x8, x7
    and  x7,  x21, x3
    slli x8,  x8, 2
    or   x8,  x8, x7
    and  x7,  x21, x3
    slli x8,  x8, 2
    or   x8,  x8, x7
    and  x6,  x8, x5
    beq  x6,  x0, eop
    sw   x8,  0(x13)
    and  x7,  x21, x3
    slli x8,  x8, 2
    or   x8,  x8, x7
    addi x13, x13, 4
    bne  x13, x12, w_top
    addi x12, x0, 0x200         # 512 words and no end
    beq  x0,  x0, result
eop_short:
    addi x9,  x0, 1
eop:
    sw   x8,  0(x13)
    addi x13, x13, 4
    addi x15, x0, 40
eop1:
    and  x7,  x21, x3
    beq  x7,  x1, eop2
    addi x15, x15, -1
    bne  x15, x0, eop1
eop2:
    addi x6,  x0, 0x400
    add  x6,  x6, x6
    sub  x12, x13, x6
    srli x12, x12, 2            # words
    addi x15, x12, 0
    slli x9,  x9, 10
    slli x9,  x9, 10
    or   x12, x12, x9
    lui  x6,  0x200
    or   x12, x12, x6
    lw   x6,  0x7C0(x0)
    srli x7,  x6, 23
    andi x7,  x7, 1
    beq  x7,  x0, result
    addi x7,  x15, -11          # a handshake is under 11 words
    blt  x7,  x0, result
    addi x20, x0, 0             # two bit times of idle before the ACK
    addi x13, x0, 0x7A0
    jal  x14, tx_pattern
    lui  x6,  0x20
    or   x12, x12, x6

# hand the result to the CPU
result:
    addi x19, x12, 0
    slli x9,  x12, 22
    srli x9,  x9, 22
    addi x13, x0, 0x400
    add  x13, x13, x13
res1:
    beq  x9,  x0, res2
    lw   x6,  0(x13)
    addi x19, x6, 0
    addi x13, x13, 4
    addi x9,  x9, -1
    beq  x0,  x0, res1
res2:
    lui  x7,  0x800
    addi x28, x7, 0             # result ready
    beq  x0,  x0, idle

bus_reset:
    addi x21, x0, 0
    addi x24, x3, 0
    lui  x15, 0x49              # 299008 bit times, 25 ms of SE0
rst1:
    addi x20, x0, 0
    addi x15, x15, -1
    bne  x15, x0, rst1
    addi x25, x3, 0
    addi x11, x31, 0
    lui  x12, 0x40
    beq  x0,  x0, result

line_state:
    and  x6,  x21, x2
    sltu x6,  x0, x6
    and  x7,  x21, x1
    sltu x7,  x0, x7
    slli x7,  x7, 1
    or   x6,  x6, x7
    slli x6,  x6, 12
    lui  x12, 0x8
    or   x12, x12, x6
    beq  x0,  x0, result

set_pattern:
    andi x9,  x6, 0xFF
    srli x7,  x6, 8
    andi x7,  x7, 1
    slli x7,  x7, 5
    addi x13, x7, 0x780
    sw   x9,  0(x13)
    addi x13, x13, 4
sp1:
    beq  x9,  x0, result
    addi x8,  x19, 0
    sw   x8,  0(x13)
    addi x13, x13, 4
    addi x9,  x9, -1
    beq  x0,  x0, sp1

# send the pattern at x13 (count word first), then let go
tx_pattern:
    lw   x15, 0(x13)
    addi x13, x13, 4
# send x15 words from x13, then let go
tx_words:
    addi x21, x1, 0
    addi x24, x3, 0
txw:
    lw   x8,  0(x13)
    and  x7,  x8, x3
    addi x20, x0, 0
    addi x21, x7, 0
    srli x8,  x8, 2
    and  x7,  x8, x3
    addi x20, x0, 0
    addi x21, x7, 0
    srli x8,  x8, 2
    and  x7,  x8, x3
    addi x20, x0, 0
    addi x21, x7, 0
    srli x8,  x8, 2
    and  x7,  x8, x3
    addi x20, x0, 0
    addi x21, x7, 0
    srli x8,  x8, 2
    and  x7,  x8, x3
    addi x20, x0, 0
    addi x21, x7, 0
    srli x8,  x8, 2
    and  x7,  x8, x3
    addi x20, x0, 0
    addi x21, x7, 0
    srli x8,  x8, 2
    and  x7,  x8, x3
    addi x20, x0, 0
    addi x21, x7, 0
    srli x8,  x8, 2
    and  x7,  x8, x3
    addi x20, x0, 0
    addi x21, x7, 0
    addi x13, x13, 4
    addi x15, x15, -1
    bne  x15, x0, txw
    addi x20, x0, 0
    addi x25, x3, 0
    jalr x0,  0(x14)
