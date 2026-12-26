# bio_usbh.s: low speed USB host port on one BIO core
#
# Quantum is a fifth of a bit.
#
# FIFO 3 takes commands and gives results.
#   event 21  command ready
#   event 22  send keep alives
#   event 23  result ready
#
# Command
#   7:0    bytes in packet 1
#   15:8   bytes in packet 2
#   22     expect an answer
#   23     ACK a DATA answer
#   31:24  0 transaction, 1 bus reset, 2 line state
# Packet bytes follow, four to a word, without the SYNC.
#
# Result
#   5:0     bytes received
#   0x80    not a whole number of bytes
#   0x100   nothing came
#   0x200   bad start
#   0x1000  ACK sent
#   0x2000  reset done
#   0x4000  line state in bits 1:0, D+ and D-
# Received bytes follow, four to a word, PID first.
.option norvc
    addi x1,  x19, 0            # D+ mask
    addi x2,  x19, 0            # D- mask
    sw   x1,  0x7C4(x0)
    sw   x2,  0x7C8(x0)
    or   x3,  x1, x2
    addi x26, x3, 0
    addi x25, x3, 0
frame:
    addi x6,  x30, 0
    srli x7,  x6, 22
    andi x7,  x7, 1
    beq  x7,  x0, no_ka
    addi x21, x0, 0             # SE0 for two bits
    addi x24, x3, 0
    addi x15, x0, 10
ka1:
    addi x20, x0, 0
    addi x15, x15, -1
    bne  x15, x0, ka1
    addi x21, x2, 0             # J for one bit
    addi x15, x0, 5
ka2:
    addi x20, x0, 0
    addi x15, x15, -1
    bne  x15, x0, ka2
    addi x25, x3, 0
no_ka:
    srli x7,  x6, 21
    andi x7,  x7, 1
    beq  x7,  x0, idle
    lui  x7,  0x200
    addi x29, x7, 0             # take the command
    addi x6,  x19, 0
    sw   x6,  0x7C0(x0)
    srli x7,  x6, 24
    addi x7,  x7, -1
    beq  x7,  x0, bus_reset
    addi x7,  x7, -1
    beq  x7,  x0, line_state
    andi x15, x6, 0xFF          # bytes in packet 1
    srli x7,  x6, 8
    andi x7,  x7, 0xFF          # bytes in packet 2
    sw   x7,  0x7CC(x0)
    add  x9,  x15, x7
    addi x9,  x9, 3
    srli x9,  x9, 2
    addi x13, x0, 0x700
load:
    beq  x9,  x0, loaded
    addi x8,  x19, 0
    sw   x8,  0(x13)
    addi x13, x13, 4
    addi x9,  x9, -1
    beq  x0,  x0, load
loaded:
    addi x13, x0, 0x700
    beq  x15, x0, no_tx1
    jal  x14, tx_packet
no_tx1:
    lw   x15, 0x7CC(x0)
    beq  x15, x0, no_tx2
    addi x9,  x0, 10            # two more bits of J between the packets
gap:
    addi x20, x0, 0
    addi x9,  x9, -1
    bne  x9,  x0, gap
    jal  x14, tx_packet
no_tx2:
    addi x25, x3, 0             # let go of the bus
    lw   x6,  0x7C0(x0)
    srli x7,  x6, 22
    andi x7,  x7, 1
    addi x12, x0, 0
    beq  x7,  x0, result

# receive
    addi x15, x0, 100           # 20 bit times for the answer to start
rx_wait:
    addi x20, x0, 0
    and  x7,  x21, x3
    bne  x7,  x2, rx_start
    addi x15, x15, -1
    bne  x15, x0, rx_wait
    addi x12, x0, 0x100
    beq  x0,  x0, result
rx_start:
    addi x11, x7, 0
    addi x4,  x0, 2
    addi x5,  x2, 0
    addi x15, x0, 60
sync:
    addi x20, x0, 0
    and  x7,  x21, x3
    beq  x7,  x11, sy_same
    addi x11, x7, 0
    addi x4,  x0, 2
    beq  x0,  x0, sy_next
sy_same:
    addi x4,  x4, -1
    bne  x4,  x0, sy_next
    addi x4,  x0, 5
    beq  x7,  x0, rx_bad
    xor  x6,  x7, x5
    addi x5,  x7, 0
    beq  x6,  x0, data_init     # two bits alike end the SYNC
sy_next:
    addi x15, x15, -1
    bne  x15, x0, sync
rx_bad:
    addi x12, x0, 0x200
    addi x15, x0, 100           # let the line settle
rx_bad1:
    addi x20, x0, 0
    addi x15, x15, -1
    bne  x15, x0, rx_bad1
    beq  x0,  x0, rx_done
data_init:
    addi x9,  x0, 8
    addi x10, x0, 1
    addi x1,  x0, 0
    addi x13, x0, 0x720
data:
    addi x20, x0, 0
    and  x7,  x21, x3
    bne  x7,  x11, d_edge
    addi x4,  x4, -1
    beq  x4,  x0, d_sample
    beq  x1,  x0, data
    addi x1,  x1, -1
    beq  x1,  x0, d_store
d_shift:
    srli x8,  x8, 1
    beq  x2,  x0, d_sh1
    ori  x8,  x8, 0x80
d_sh1:
    addi x9,  x9, -1
    beq  x0,  x0, data
d_store:
    bne  x9,  x0, data
    addi x9,  x0, 8
    sb   x8,  0(x13)
    addi x13, x13, 1
    andi x13, x13, 0x72F
    beq  x0,  x0, data
d_edge:
    addi x11, x7, 0
    addi x4,  x0, 2
    beq  x1,  x0, data
    addi x1,  x1, -1
    bne  x1,  x0, d_shift
    beq  x0,  x0, d_store
d_sample:
    addi x4,  x0, 5
    beq  x7,  x0, rx_eop
    xor  x6,  x7, x5
    addi x5,  x7, 0
    bne  x6,  x0, d_zero
    addi x10, x10, 1
    addi x6,  x10, -7
    beq  x6,  x0, rx_bad        # seven ones in a row
    addi x2,  x0, 1
    addi x1,  x0, 2
    beq  x0,  x0, data
d_zero:
    addi x6,  x10, -6
    addi x10, x0, 0
    beq  x6,  x0, data          # stuffed bit
    addi x2,  x0, 0
    addi x1,  x0, 2
    beq  x0,  x0, data
rx_eop:
    lw   x2,  0x7C8(x0)
    addi x15, x0, 24
eop1:
    addi x20, x0, 0
    and  x7,  x21, x3
    beq  x7,  x2, eop2
    addi x15, x15, -1
    bne  x15, x0, eop1
eop2:
    addi x12, x13, -0x720       # bytes received
    addi x6,  x9, -8
    beq  x6,  x0, aligned
    ori  x12, x12, 0x80
    beq  x0,  x0, rx_done
aligned:
    lw   x6,  0x7C0(x0)
    srli x7,  x6, 23
    andi x7,  x7, 1
    beq  x7,  x0, rx_done
    lbu  x6,  0x720(x0)
    addi x7,  x6, -0xC3
    beq  x7,  x0, ack
    addi x7,  x6, -0x4B
    bne  x7,  x0, rx_done
ack:
    lw   x1,  0x7C4(x0)
    addi x15, x0, 5             # a bit of idle, then the ACK
ack1:
    addi x20, x0, 0
    addi x15, x15, -1
    bne  x15, x0, ack1
    addi x6,  x0, 0xD2
    sb   x6,  0x700(x0)
    addi x13, x0, 0x700
    addi x15, x0, 1
    jal  x14, tx_packet
    addi x25, x3, 0
    lui  x6,  0x1
    or   x12, x12, x6
rx_done:
    lw   x1,  0x7C4(x0)
    lw   x2,  0x7C8(x0)

# hand the result to the CPU
result:
    addi x19, x12, 0
    andi x9,  x12, 0x3F
    addi x9,  x9, 3
    srli x9,  x9, 2
    addi x13, x0, 0x720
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
idle:
    lui  x15, 0x2
    addi x15, x15, -1692        # 6500 quanta, 0.87 ms
idle1:
    addi x20, x0, 0
    addi x15, x15, -1
    bne  x15, x0, idle1
    beq  x0,  x0, frame

bus_reset:
    addi x21, x0, 0
    addi x24, x3, 0
    lui  x15, 0x2E              # 188416 quanta, 25 ms of SE0
rst1:
    addi x20, x0, 0
    addi x15, x15, -1
    bne  x15, x0, rst1
    addi x25, x3, 0
    lui  x12, 0x2
    beq  x0,  x0, result

line_state:
    and  x6,  x21, x2
    sltu x6,  x0, x6
    and  x7,  x21, x1
    sltu x7,  x0, x7
    slli x7,  x7, 1
    or   x6,  x6, x7
    lui  x12, 0x4
    or   x12, x12, x6
    addi x19, x12, 0
    beq  x0,  x0, res2

# send x15 bytes from x13 after a SYNC, then EOP; leaves J driven
tx_packet:
    addi x11, x2, 0
    addi x21, x11, 0
    addi x24, x3, 0
    addi x10, x0, 0
    addi x8,  x0, 0x80
tx_byte:
    addi x9,  x0, 8
tx_bit:
    andi x6,  x8, 1
    srli x8,  x8, 1
    beq  x6,  x0, tx_zero
    addi x10, x10, 1
    beq  x0,  x0, tx_emit
tx_zero:
    xor  x11, x11, x3
    addi x10, x0, 0
tx_emit:
    addi x20, x0, 0
    addi x20, x0, 0
    addi x20, x0, 0
    addi x20, x0, 0
    addi x20, x0, 0
    addi x21, x11, 0
    addi x6,  x10, -6
    bne  x6,  x0, tx_next
    xor  x11, x11, x3           # stuff a zero after six ones
    addi x10, x0, 0
    addi x20, x0, 0
    addi x20, x0, 0
    addi x20, x0, 0
    addi x20, x0, 0
    addi x20, x0, 0
    addi x21, x11, 0
tx_next:
    addi x9,  x9, -1
    bne  x9,  x0, tx_bit
    beq  x15, x0, tx_eop
    lbu  x8,  0(x13)
    addi x13, x13, 1
    addi x15, x15, -1
    beq  x0,  x0, tx_byte
tx_eop:
    addi x20, x0, 0
    addi x20, x0, 0
    addi x20, x0, 0
    addi x20, x0, 0
    addi x20, x0, 0
    addi x21, x0, 0             # SE0 for two bits
    addi x9,  x0, 10
tx_e1:
    addi x20, x0, 0
    addi x9,  x9, -1
    bne  x9,  x0, tx_e1
    addi x21, x2, 0             # J for one bit
    addi x9,  x0, 5
tx_e2:
    addi x20, x0, 0
    addi x9,  x9, -1
    bne  x9,  x0, tx_e2
    jalr x0,  0(x14)
