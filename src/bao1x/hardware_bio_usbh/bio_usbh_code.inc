/* made by biotool from bio_usbh.s, do not edit */
    0x00098093,  /* 000: addi x1,x19,0 */
    0x00098113,  /* 004: addi x2,x19,0 */
    0x7C102223,  /* 008: sw x1,1988(x0) # 7c4 <tx_e2+0x39c> */
    0x7C202423,  /* 00C: sw x2,1992(x0) # 7c8 <tx_e2+0x3a0> */
    0x0020E1B3,  /* 010: or x3,x1,x2 */
    0x00018D13,  /* 014: addi x26,x3,0 */
    0x00018C93,  /* 018: addi x25,x3,0 */
    0x000F0313,  /* 01C: addi x6,x30,0 */
    0x01635393,  /* 020: srli x7,x6,0x16 */
    0x0013F393,  /* 024: andi x7,x7,1 */
    0x02038A63,  /* 028: beq x7,x0,5c <no_ka> */
    0x00000A93,  /* 02C: addi x21,x0,0 */
    0x00018C13,  /* 030: addi x24,x3,0 */
    0x00A00793,  /* 034: addi x15,x0,10 */
    0x00000A13,  /* 038: addi x20,x0,0 */
    0xFFF78793,  /* 03C: addi x15,x15,-1 */
    0xFE079CE3,  /* 040: bne x15,x0,38 <ka1> */
    0x00010A93,  /* 044: addi x21,x2,0 */
    0x00500793,  /* 048: addi x15,x0,5 */
    0x00000A13,  /* 04C: addi x20,x0,0 */
    0xFFF78793,  /* 050: addi x15,x15,-1 */
    0xFE079CE3,  /* 054: bne x15,x0,4c <ka2> */
    0x00018C93,  /* 058: addi x25,x3,0 */
    0x01535393,  /* 05C: srli x7,x6,0x15 */
    0x0013F393,  /* 060: andi x7,x7,1 */
    0x2A038063,  /* 064: beq x7,x0,304 <idle> */
    0x002003B7,  /* 068: lui x7,0x200 */
    0x00038E93,  /* 06C: addi x29,x7,0 # 200000 <tx_e2+0x1ffbd8> */
    0x00098313,  /* 070: addi x6,x19,0 */
    0x7C602023,  /* 074: sw x6,1984(x0) # 7c0 <tx_e2+0x398> */
    0x01835393,  /* 078: srli x7,x6,0x18 */
    0xFFF38393,  /* 07C: addi x7,x7,-1 */
    0x28038E63,  /* 080: beq x7,x0,31c <bus_reset> */
    0xFFF38393,  /* 084: addi x7,x7,-1 */
    0x2A038C63,  /* 088: beq x7,x0,340 <line_state> */
    0x0FF37793,  /* 08C: andi x15,x6,255 */
    0x00835393,  /* 090: srli x7,x6,0x8 */
    0x0FF3F393,  /* 094: andi x7,x7,255 */
    0x7C702623,  /* 098: sw x7,1996(x0) # 7cc <tx_e2+0x3a4> */
    0x007784B3,  /* 09C: add x9,x15,x7 */
    0x00348493,  /* 0A0: addi x9,x9,3 */
    0x0024D493,  /* 0A4: srli x9,x9,0x2 */
    0x70000693,  /* 0A8: addi x13,x0,1792 */
    0x00048C63,  /* 0AC: beq x9,x0,c4 <loaded> */
    0x00098413,  /* 0B0: addi x8,x19,0 */
    0x0086A023,  /* 0B4: sw x8,0(x13) */
    0x00468693,  /* 0B8: addi x13,x13,4 */
    0xFFF48493,  /* 0BC: addi x9,x9,-1 */
    0xFE0006E3,  /* 0C0: beq x0,x0,ac <load> */
    0x70000693,  /* 0C4: addi x13,x0,1792 */
    0x00078463,  /* 0C8: beq x15,x0,d0 <no_tx1> */
    0x29C0076F,  /* 0CC: jal x14,368 <tx_packet> */
    0x7CC02783,  /* 0D0: lw x15,1996(x0) # 7cc <tx_e2+0x3a4> */
    0x00078C63,  /* 0D4: beq x15,x0,ec <no_tx2> */
    0x00A00493,  /* 0D8: addi x9,x0,10 */
    0x00000A13,  /* 0DC: addi x20,x0,0 */
    0xFFF48493,  /* 0E0: addi x9,x9,-1 */
    0xFE049CE3,  /* 0E4: bne x9,x0,dc <gap> */
    0x2800076F,  /* 0E8: jal x14,368 <tx_packet> */
    0x00018C93,  /* 0EC: addi x25,x3,0 */
    0x7C002303,  /* 0F0: lw x6,1984(x0) # 7c0 <tx_e2+0x398> */
    0x01635393,  /* 0F4: srli x7,x6,0x16 */
    0x0013F393,  /* 0F8: andi x7,x7,1 */
    0x00000613,  /* 0FC: addi x12,x0,0 */
    0x1C038863,  /* 100: beq x7,x0,2d0 <result> */
    0x06400793,  /* 104: addi x15,x0,100 */
    0x00000A13,  /* 108: addi x20,x0,0 */
    0x003AF3B3,  /* 10C: and x7,x21,x3 */
    0x00239A63,  /* 110: bne x7,x2,124 <rx_start> */
    0xFFF78793,  /* 114: addi x15,x15,-1 */
    0xFE0798E3,  /* 118: bne x15,x0,108 <rx_wait> */
    0x10000613,  /* 11C: addi x12,x0,256 */
    0x1A000863,  /* 120: beq x0,x0,2d0 <result> */
    0x00038593,  /* 124: addi x11,x7,0 */
    0x00200213,  /* 128: addi x4,x0,2 */
    0x00010293,  /* 12C: addi x5,x2,0 */
    0x03C00793,  /* 130: addi x15,x0,60 */
    0x00000A13,  /* 134: addi x20,x0,0 */
    0x003AF3B3,  /* 138: and x7,x21,x3 */
    0x00B38863,  /* 13C: beq x7,x11,14c <sy_same> */
    0x00038593,  /* 140: addi x11,x7,0 */
    0x00200213,  /* 144: addi x4,x0,2 */
    0x02000063,  /* 148: beq x0,x0,168 <sy_next> */
    0xFFF20213,  /* 14C: addi x4,x4,-1 # ffffffff <tx_e2+0xfffffbd7> */
    0x00021C63,  /* 150: bne x4,x0,168 <sy_next> */
    0x00500213,  /* 154: addi x4,x0,5 */
    0x00038C63,  /* 158: beq x7,x0,170 <rx_bad> */
    0x0053C333,  /* 15C: xor x6,x7,x5 */
    0x00038293,  /* 160: addi x5,x7,0 */
    0x02030263,  /* 164: beq x6,x0,188 <data_init> */
    0xFFF78793,  /* 168: addi x15,x15,-1 */
    0xFC0794E3,  /* 16C: bne x15,x0,134 <sync> */
    0x20000613,  /* 170: addi x12,x0,512 */
    0x06400793,  /* 174: addi x15,x0,100 */
    0x00000A13,  /* 178: addi x20,x0,0 */
    0xFFF78793,  /* 17C: addi x15,x15,-1 */
    0xFE079CE3,  /* 180: bne x15,x0,178 <rx_bad1> */
    0x14000263,  /* 184: beq x0,x0,2c8 <rx_done> */
    0x00800493,  /* 188: addi x9,x0,8 */
    0x00100513,  /* 18C: addi x10,x0,1 */
    0x00000093,  /* 190: addi x1,x0,0 */
    0x72000693,  /* 194: addi x13,x0,1824 */
    0x00000A13,  /* 198: addi x20,x0,0 */
    0x003AF3B3,  /* 19C: and x7,x21,x3 */
    0x04B39263,  /* 1A0: bne x7,x11,1e4 <d_edge> */
    0xFFF20213,  /* 1A4: addi x4,x4,-1 # ffffffff <tx_e2+0xfffffbd7> */
    0x04020A63,  /* 1A8: beq x4,x0,1fc <d_sample> */
    0xFE0086E3,  /* 1AC: beq x1,x0,198 <data> */
    0xFFF08093,  /* 1B0: addi x1,x1,-1 */
    0x00008C63,  /* 1B4: beq x1,x0,1cc <d_store> */
    0x00145413,  /* 1B8: srli x8,x8,0x1 */
    0x00010463,  /* 1BC: beq x2,x0,1c4 <d_sh1> */
    0x08046413,  /* 1C0: ori x8,x8,128 */
    0xFFF48493,  /* 1C4: addi x9,x9,-1 */
    0xFC0008E3,  /* 1C8: beq x0,x0,198 <data> */
    0xFC0496E3,  /* 1CC: bne x9,x0,198 <data> */
    0x00800493,  /* 1D0: addi x9,x0,8 */
    0x00868023,  /* 1D4: sb x8,0(x13) */
    0x00168693,  /* 1D8: addi x13,x13,1 */
    0x72F6F693,  /* 1DC: andi x13,x13,1839 */
    0xFA000CE3,  /* 1E0: beq x0,x0,198 <data> */
    0x00038593,  /* 1E4: addi x11,x7,0 */
    0x00200213,  /* 1E8: addi x4,x0,2 */
    0xFA0086E3,  /* 1EC: beq x1,x0,198 <data> */
    0xFFF08093,  /* 1F0: addi x1,x1,-1 */
    0xFC0092E3,  /* 1F4: bne x1,x0,1b8 <d_shift> */
    0xFC000AE3,  /* 1F8: beq x0,x0,1cc <d_store> */
    0x00500213,  /* 1FC: addi x4,x0,5 */
    0x04038063,  /* 200: beq x7,x0,240 <rx_eop> */
    0x0053C333,  /* 204: xor x6,x7,x5 */
    0x00038293,  /* 208: addi x5,x7,0 */
    0x00031E63,  /* 20C: bne x6,x0,228 <d_zero> */
    0x00150513,  /* 210: addi x10,x10,1 */
    0xFF950313,  /* 214: addi x6,x10,-7 */
    0xF4030CE3,  /* 218: beq x6,x0,170 <rx_bad> */
    0x00100113,  /* 21C: addi x2,x0,1 */
    0x00200093,  /* 220: addi x1,x0,2 */
    0xF6000AE3,  /* 224: beq x0,x0,198 <data> */
    0xFFA50313,  /* 228: addi x6,x10,-6 */
    0x00000513,  /* 22C: addi x10,x0,0 */
    0xF60304E3,  /* 230: beq x6,x0,198 <data> */
    0x00000113,  /* 234: addi x2,x0,0 */
    0x00200093,  /* 238: addi x1,x0,2 */
    0xF4000EE3,  /* 23C: beq x0,x0,198 <data> */
    0x7C802103,  /* 240: lw x2,1992(x0) # 7c8 <tx_e2+0x3a0> */
    0x01800793,  /* 244: addi x15,x0,24 */
    0x00000A13,  /* 248: addi x20,x0,0 */
    0x003AF3B3,  /* 24C: and x7,x21,x3 */
    0x00238663,  /* 250: beq x7,x2,25c <eop2> */
    0xFFF78793,  /* 254: addi x15,x15,-1 */
    0xFE0798E3,  /* 258: bne x15,x0,248 <eop1> */
    0x8E068613,  /* 25C: addi x12,x13,-1824 */
    0xFF848313,  /* 260: addi x6,x9,-8 */
    0x00030663,  /* 264: beq x6,x0,270 <aligned> */
    0x08066613,  /* 268: ori x12,x12,128 */
    0x04000E63,  /* 26C: beq x0,x0,2c8 <rx_done> */
    0x7C002303,  /* 270: lw x6,1984(x0) # 7c0 <tx_e2+0x398> */
    0x01735393,  /* 274: srli x7,x6,0x17 */
    0x0013F393,  /* 278: andi x7,x7,1 */
    0x04038663,  /* 27C: beq x7,x0,2c8 <rx_done> */
    0x72004303,  /* 280: lbu x6,1824(x0) # 720 <tx_e2+0x2f8> */
    0xF3D30393,  /* 284: addi x7,x6,-195 */
    0x00038663,  /* 288: beq x7,x0,294 <ack> */
    0xFB530393,  /* 28C: addi x7,x6,-75 */
    0x02039C63,  /* 290: bne x7,x0,2c8 <rx_done> */
    0x7C402083,  /* 294: lw x1,1988(x0) # 7c4 <tx_e2+0x39c> */
    0x00500793,  /* 298: addi x15,x0,5 */
    0x00000A13,  /* 29C: addi x20,x0,0 */
    0xFFF78793,  /* 2A0: addi x15,x15,-1 */
    0xFE079CE3,  /* 2A4: bne x15,x0,29c <ack1> */
    0x0D200313,  /* 2A8: addi x6,x0,210 */
    0x70600023,  /* 2AC: sb x6,1792(x0) # 700 <tx_e2+0x2d8> */
    0x70000693,  /* 2B0: addi x13,x0,1792 */
    0x00100793,  /* 2B4: addi x15,x0,1 */
    0x0B00076F,  /* 2B8: jal x14,368 <tx_packet> */
    0x00018C93,  /* 2BC: addi x25,x3,0 */
    0x00001337,  /* 2C0: lui x6,0x1 */
    0x00666633,  /* 2C4: or x12,x12,x6 */
    0x7C402083,  /* 2C8: lw x1,1988(x0) # 7c4 <tx_e2+0x39c> */
    0x7C802103,  /* 2CC: lw x2,1992(x0) # 7c8 <tx_e2+0x3a0> */
    0x00060993,  /* 2D0: addi x19,x12,0 */
    0x03F67493,  /* 2D4: andi x9,x12,63 */
    0x00348493,  /* 2D8: addi x9,x9,3 */
    0x0024D493,  /* 2DC: srli x9,x9,0x2 */
    0x72000693,  /* 2E0: addi x13,x0,1824 */
    0x00048C63,  /* 2E4: beq x9,x0,2fc <res2> */
    0x0006A303,  /* 2E8: lw x6,0(x13) */
    0x00030993,  /* 2EC: addi x19,x6,0 # 1000 <tx_e2+0xbd8> */
    0x00468693,  /* 2F0: addi x13,x13,4 */
    0xFFF48493,  /* 2F4: addi x9,x9,-1 */
    0xFE0006E3,  /* 2F8: beq x0,x0,2e4 <res1> */
    0x008003B7,  /* 2FC: lui x7,0x800 */
    0x00038E13,  /* 300: addi x28,x7,0 # 800000 <tx_e2+0x7ffbd8> */
    0x000027B7,  /* 304: lui x15,0x2 */
    0x96478793,  /* 308: addi x15,x15,-1692 # 1964 <tx_e2+0x153c> */
    0x00000A13,  /* 30C: addi x20,x0,0 */
    0xFFF78793,  /* 310: addi x15,x15,-1 */
    0xFE079CE3,  /* 314: bne x15,x0,30c <idle1> */
    0xD00002E3,  /* 318: beq x0,x0,1c <frame> */
    0x00000A93,  /* 31C: addi x21,x0,0 */
    0x00018C13,  /* 320: addi x24,x3,0 */
    0x0002E7B7,  /* 324: lui x15,0x2e */
    0x00000A13,  /* 328: addi x20,x0,0 */
    0xFFF78793,  /* 32C: addi x15,x15,-1 # 2dfff <tx_e2+0x2dbd7> */
    0xFE079CE3,  /* 330: bne x15,x0,328 <rst1> */
    0x00018C93,  /* 334: addi x25,x3,0 */
    0x00002637,  /* 338: lui x12,0x2 */
    0xF8000AE3,  /* 33C: beq x0,x0,2d0 <result> */
    0x002AF333,  /* 340: and x6,x21,x2 */
    0x00603333,  /* 344: sltu x6,x0,x6 */
    0x001AF3B3,  /* 348: and x7,x21,x1 */
    0x007033B3,  /* 34C: sltu x7,x0,x7 */
    0x00139393,  /* 350: slli x7,x7,0x1 */
    0x00736333,  /* 354: or x6,x6,x7 */
    0x00004637,  /* 358: lui x12,0x4 */
    0x00666633,  /* 35C: or x12,x12,x6 */
    0x00060993,  /* 360: addi x19,x12,0 # 4000 <tx_e2+0x3bd8> */
    0xF8000CE3,  /* 364: beq x0,x0,2fc <res2> */
    0x00010593,  /* 368: addi x11,x2,0 */
    0x00058A93,  /* 36C: addi x21,x11,0 */
    0x00018C13,  /* 370: addi x24,x3,0 */
    0x00000513,  /* 374: addi x10,x0,0 */
    0x08000413,  /* 378: addi x8,x0,128 */
    0x00800493,  /* 37C: addi x9,x0,8 */
    0x00147313,  /* 380: andi x6,x8,1 */
    0x00145413,  /* 384: srli x8,x8,0x1 */
    0x00030663,  /* 388: beq x6,x0,394 <tx_zero> */
    0x00150513,  /* 38C: addi x10,x10,1 */
    0x00000663,  /* 390: beq x0,x0,39c <tx_emit> */
    0x0035C5B3,  /* 394: xor x11,x11,x3 */
    0x00000513,  /* 398: addi x10,x0,0 */
    0x00000A13,  /* 39C: addi x20,x0,0 */
    0x00000A13,  /* 3A0: addi x20,x0,0 */
    0x00000A13,  /* 3A4: addi x20,x0,0 */
    0x00000A13,  /* 3A8: addi x20,x0,0 */
    0x00000A13,  /* 3AC: addi x20,x0,0 */
    0x00058A93,  /* 3B0: addi x21,x11,0 */
    0xFFA50313,  /* 3B4: addi x6,x10,-6 */
    0x02031263,  /* 3B8: bne x6,x0,3dc <tx_next> */
    0x0035C5B3,  /* 3BC: xor x11,x11,x3 */
    0x00000513,  /* 3C0: addi x10,x0,0 */
    0x00000A13,  /* 3C4: addi x20,x0,0 */
    0x00000A13,  /* 3C8: addi x20,x0,0 */
    0x00000A13,  /* 3CC: addi x20,x0,0 */
    0x00000A13,  /* 3D0: addi x20,x0,0 */
    0x00000A13,  /* 3D4: addi x20,x0,0 */
    0x00058A93,  /* 3D8: addi x21,x11,0 */
    0xFFF48493,  /* 3DC: addi x9,x9,-1 */
    0xFA0490E3,  /* 3E0: bne x9,x0,380 <tx_bit> */
    0x00078A63,  /* 3E4: beq x15,x0,3f8 <tx_eop> */
    0x0006C403,  /* 3E8: lbu x8,0(x13) */
    0x00168693,  /* 3EC: addi x13,x13,1 */
    0xFFF78793,  /* 3F0: addi x15,x15,-1 */
    0xF80004E3,  /* 3F4: beq x0,x0,37c <tx_byte> */
    0x00000A13,  /* 3F8: addi x20,x0,0 */
    0x00000A13,  /* 3FC: addi x20,x0,0 */
    0x00000A13,  /* 400: addi x20,x0,0 */
    0x00000A13,  /* 404: addi x20,x0,0 */
    0x00000A13,  /* 408: addi x20,x0,0 */
    0x00000A93,  /* 40C: addi x21,x0,0 */
    0x00A00493,  /* 410: addi x9,x0,10 */
    0x00000A13,  /* 414: addi x20,x0,0 */
    0xFFF48493,  /* 418: addi x9,x9,-1 */
    0xFE049CE3,  /* 41C: bne x9,x0,414 <tx_e1> */
    0x00010A93,  /* 420: addi x21,x2,0 */
    0x00500493,  /* 424: addi x9,x0,5 */
    0x00000A13,  /* 428: addi x20,x0,0 */
    0xFFF48493,  /* 42C: addi x9,x9,-1 */
    0xFE049CE3,  /* 430: bne x9,x0,428 <tx_e2> */
    0x00070067,  /* 434: jalr x0,0(x14) */
