/*
 * bio.c
 * BIO coprocessor driver for the Baochip-1x
 * Based on the Rust HAL (bao1x-hal/src/bio_hw.rs).
 * Does not track which cores or pins are in use.
 */

#include "hardware/bio.h"
#define BAO_DRIVER
#include "bao/bao_forbidden.h"
#include "sevs_runtime.h"

/* Clock registers, needed to go from boot1's 350 MHz to 700 MHz */
#define SFR_CGUFD_CFGFDCR_0_4_0   (0x40040000u + 0x14u)
#define SYSCTRL_SFR_CGUSET        (0x40040000u + 0x2cu)
#ifdef BAO_MMU
/* The CGU page is machine mode only; src/mmu writes the same two values. */
void bao_mmu_bio_clock(int fast);
#endif
/* Kept for the divider calculations */
static uint32_t s_fclk_hz = 0;

/*
 * Fix for a stale start. A stopped core runs its old code for about one
 * pclk before a restart lands, so stop every core on an ebreak and start
 * only cores that are trapped there.
 */

/* ebreak, traps the core */
#define BIO_EBREAK_WORD 0x00100073u

/* Polls while a parked core traps, about 3 us */
#define BIO_PARK_POLLS  128u

/* Polls while mem_init runs */
#define BIO_INIT_POLLS  4096u

/* Whole RAM copy for the second park attempt (see bio_park). */
static uint32_t s_park_ram[BIO_IMEM_WORDS];

/* Three APB reads, long enough for a CTRL write to reach the cores */
static void ctrl_settle(void)
{
    (void)BIO_SFR_CFGINFO;
    (void)BIO_SFR_CFGINFO;
    (void)BIO_SFR_CFGINFO;
}

/* Write SFR_CTRL and wait out its crossing. */
static void ctrl_write(uint32_t v)
{
    BIO_SFR_CTRL = v;
    ctrl_settle();
}

/* Only the four enable bits read back */
static uint32_t ctrl_enabled(void)
{
    return BIO_SFR_CTRL & 0xFu;
}

static volatile uint32_t *bio_reg(uint32_t offset)
{
    return (volatile uint32_t *)(BIO_BDMA_BASE + offset);
}

/* the cores of mask that do not report trap */
static uint32_t not_trapped(uint32_t mask)
{
    uint32_t c, left = 0;
    for (c = 0; c < 4; c++) {
        if ((mask & (1u << c)) && !bio_core_trapped(c)) {
            left |= 1u << c;
        }
    }
    return left;
}

/*
 * Try to park the cores in need. Returns the ones that did not trap.
 * whole fills the IMEM with ebreak, otherwise word 0 only.
 * Divider 0 keeps the core clock running so the reset lands.
 */
static uint32_t park_attempt(uint32_t need, int whole)
{
    uint32_t c, i, ext, word0[4] = {0, 0, 0, 0}, qdiv[4] = {0, 0, 0, 0};

    ext = BIO_SFR_EXTCLOCK;
    for (c = 0; c < 4; c++) {
        volatile uint32_t *imem = bio_imem(c);
        if (!(need & (1u << c))) {
            continue;
        }
        qdiv[c] = *bio_reg(0x50u + 4u * c);
        *bio_reg(0x50u + 4u * c) = 0;
        if (whole) {
            for (i = 0; i < BIO_IMEM_WORDS; i++) {
                s_park_ram[i] = imem[i];
                imem[i] = BIO_EBREAK_WORD;
            }
        } else {
            word0[c] = imem[0];
            imem[0] = BIO_EBREAK_WORD;
        }
    }
    BIO_SFR_EXTCLOCK = ext & ~need;
    for (c = 0; c < 4; c++) {
        if (need & (1u << c)) {
            (void)bio_imem(c)[0];
        }
    }

    /* enable and restart only these cores, leave the others as they are */
    ctrl_write(ctrl_enabled() | need | (need << 4));
    for (i = 0; i < BIO_PARK_POLLS && not_trapped(need); i++) {
    }
    BIO_SFR_CTRL = ctrl_enabled() & ~need;

    /* The cores have stopped by the next access */
    for (c = 0; c < 4; c++) {
        volatile uint32_t *imem = bio_imem(c);
        if (!(need & (1u << c))) {
            continue;
        }
        if (whole) {
            for (i = 0; i < BIO_IMEM_WORDS; i++) {
                imem[i] = s_park_ram[i];
            }
        } else {
            imem[0] = word0[c];
        }
        *bio_reg(0x50u + 4u * c) = qdiv[c];
    }
    BIO_SFR_EXTCLOCK = (BIO_SFR_EXTCLOCK & ~need) | (ext & need);
    ctrl_settle();
    return not_trapped(need);
}

/*
 * Leave the stopped cores in mask trapped on ebreak, IMEM and settings kept.
 * If word 0 is not enough, try again with the whole IMEM as ebreak.
 * keep_fifo saves the FIFO words. Do not call from an interrupt.
 */
static void bio_park(uint32_t mask, int keep_fifo)
{
    uint32_t level, c, i, n, left, running;
    uint32_t count[4];
    uint32_t keep[4][9];

    mask &= 0xFu & ~ctrl_enabled();
    if (mask == 0) {
        return;
    }

    level = BIO_SFR_FLEVEL;
    for (c = 0; c < 4; c++) {
        count[c] = 0;
        if (!keep_fifo || !(mask & (1u << c))) {
            continue;
        }
        /* a FIFO holds at most nine words (eight and the output register) */
        n = (level >> (4u * c)) & 0xFu;
        if (n > 9u) {
            n = 9u;
        }
        count[c] = n;
        for (i = 0; i < n; i++) {
            keep[c][i] = *bio_reg(0x20u + 4u * c);
        }
    }

    /* Cores that trapped just now get a second try to land on our ebreak */
    running = not_trapped(mask);
    left = park_attempt(mask, 0);
    for (c = 0; c < 4; c++) {
        if (left & (1u << c)) {
            (void)park_attempt(1u << c, 1);
        }
    }
    if (running) {
        (void)park_attempt(running, 0);
    }

    for (c = 0; c < 4; c++) {
        for (i = 0; i < count[c]; i++) {
            *bio_reg(0x10u + 4u * c) = keep[c][i];
        }
    }
}

/**
 * @brief Open a DMA window so BIO cores can reach a memory range.
 *
 * BIO access to memory is closed at reset and a closed read returns zero.
 * Windows are rounded out to 4 KB pages.
 * @param[in] window Window index, 0 to 3.
 * @param[in] addr Start address.
 * @param[in] len Length in bytes.
 * @return 0 on success, -1 on a bad window index or zero length.
 * @req REQ-DABAO-BIO-0012
 */
int bio_allow_range(uint32_t window, uint32_t addr, uint32_t len)
{
    volatile uint32_t *base_reg;
    volatile uint32_t *bounds_reg;
    uint32_t first_page, last_page;

    SEVS_ASSERT(window < 4);
    if (window >= 4) return -1;
    if (len == 0) return -1;

    /*
     * Refuse boot0, boot1, the counters and the boot chain registers.
     * A BIO write there bricks the chip and the MMU does not cover BIO cores.
     */
    if (len - 1u > 0xFFFFFFFFu - addr) return -1;
    {
        uint32_t last = addr + (len - 1u);
        if (last >= 0x60000000u && addr < 0x60060000u) {
            SEVS_ASSERT(0);   /* window overlaps boot0 or boot1 */
            return -1;
        }
        if (last >= 0x603DA000u && addr < 0x61000000u) {
            SEVS_ASSERT(0);   /* window overlaps the security region */
            return -1;
        }
        if (last >= 0x40000000u && addr < 0x40010000u) {
            SEVS_ASSERT(0);   /* window overlaps the RRAM controller */
            return -1;
        }
        if (last >= 0x40040000u && addr < 0x40080000u) {
            SEVS_ASSERT(0);   /* window overlaps the boot chain registers */
            return -1;
        }
        first_page = addr >> 12;
        last_page  = last >> 12;
    }

    base_reg   = (volatile uint32_t *)(BIO_BDMA_BASE + 0xE0 + window * 8);
    bounds_reg = (volatile uint32_t *)(BIO_BDMA_BASE + 0xE4 + window * 8);

    *base_reg   = first_page & 0xFFFFFu;
    *bounds_reg = (last_page - first_page + 1u) & 0xFFFFFu;
    __asm__ volatile ("fence" ::: "memory");

    return 0;
}

/** @brief Initialize the BIO coprocessor: halt all cores, fill IMEM, drain FIFOs.
 *  @param[in] fclk_hz Core clock frequency in Hz (used for divider calculations).
 *  @return 0 on success, -1 if IMEM or CFGINFO verification fails.
 *  @req REQ-DABAO-BIO-0001 */
int bio_init(uint32_t fclk_hz)
{
    SEVS_ASSERT(fclk_hz > 0);

    uint32_t i;

    s_fclk_hz = fclk_hz;

    /* Set the BIO clock first, above 400 MHz needs fast mode */
#ifdef BAO_MMU
    bao_mmu_bio_clock(fclk_hz > 400000000u);
#else
    if (fclk_hz > 400000000u) {
        BAO_DRIVER_WRITE32(SFR_CGUFD_CFGFDCR_0_4_0, 0x070001ffu);   /* fast mode  */
        BAO_DRIVER_WRITE32(SYSCTRL_SFR_CGUSET, 0x32u);
    } else {
        BAO_DRIVER_WRITE32(SFR_CGUFD_CFGFDCR_0_4_0, 0x0700017fu);   /* slow mode  */
        BAO_DRIVER_WRITE32(SYSCTRL_SFR_CGUSET, 0x32u);
    }
#endif

    /* Stop all cores */
    BIO_SFR_CTRL = 0x0;

    /* Set clocking mode to isochronous (0b11) for lowest latency */
    BIO_SFR_CONFIG = BIO_CONFIG_CLOCKING_MODE(3);

    /* Clear all clock dividers and external clock config */
    BIO_SFR_EXTCLOCK = 0;
    BIO_SFR_QDIV0 = 0;
    BIO_SFR_QDIV1 = 0;
    BIO_SFR_QDIV2 = 0;
    BIO_SFR_QDIV3 = 0;

    /* Fill the IMEM with halts, core 0 must be off for this */
    for (i = 0; i < 4; i++) {
        volatile uint32_t *imem = bio_imem(i);
        uint32_t w;
        for (w = 0; w < BIO_IMEM_WORDS; w++) {
            imem[w] = BIO_HALT_WORD;
        }
    }

    /* Verify IMEM fill for each core */
    for (i = 0; i < 4; i++) {
        volatile uint32_t *imem = bio_imem(i);
        uint32_t w;
        for (w = 0; w < BIO_IMEM_WORDS; w++) {
            if (imem[w] != BIO_HALT_WORD) {
                return -1;
            }
        }
    }

    /* Run the cores briefly, then drain the FIFOs, same as the Rust HAL */
    BIO_SFR_CTRL = BIO_CTRL_START_ALL;

    /* Read each FIFO 16 times to drain any stale data */
    for (i = 0; i < 16; i++) {
        (void)BIO_SFR_RXF0;
        (void)BIO_SFR_RXF1;
        (void)BIO_SFR_RXF2;
        (void)BIO_SFR_RXF3;
    }

    /* Clear FIFO pointers */
    BIO_SFR_FIFO_CLR = 0xF;

    /* Stop all cores again */
    BIO_SFR_CTRL = 0x0;

    /*
     * Run a short load and store test on each core
     *   sw x0, 0x20(x0)
     *   lw t0, 0x20(x0)
     *   li sp, 0x61200000
     *   addi sp, sp, -4
     *   sw x0, 0(sp)
     *   lw t0, 0(sp)
     *   ebreak
     */
    static const uint32_t mem_init[] = {
        0x02002023,  /* sw x0, 0x20(x0) */
        0x02002283,  /* lw t0, 0x20(x0) */
        0x61200137,  /* lui sp, 0x61200 */
        0xFFC10113,  /* addi sp, sp, -4 */
        0x00012023,  /* sw x0, 0(sp)    */
        0x00012283,  /* lw t0, 0(sp)    */
        BIO_EBREAK_WORD,  /* ebreak (trap, parked) */
    };
    uint32_t mem_init_len = sizeof(mem_init) / sizeof(mem_init[0]);

    for (i = 0; i < 4; i++) {
        volatile uint32_t *imem = bio_imem(i);
        uint32_t w;

        /* Load the init code */
        for (w = 0; w < mem_init_len; w++) {
            imem[w] = mem_init[w];
        }

        /* Run just this core briefly */
        BIO_SFR_CTRL = BIO_CTRL_START(i);

        /* Drain FIFOs again */
        uint32_t j;
        for (j = 0; j < 16; j++) {
            (void)BIO_SFR_RXF0;
            (void)BIO_SFR_RXF1;
            (void)BIO_SFR_RXF2;
            (void)BIO_SFR_RXF3;
        }

        /* Wait for the trap, then stop the core */
        for (j = 0; j < BIO_INIT_POLLS && !bio_core_trapped(i); j++) {
        }
        ctrl_write(0x0);
        if (!bio_core_trapped(i)) {
            bio_park(1u << i, 1);
        }
    }

    /* Final FIFO clear */
    BIO_SFR_FIFO_CLR = 0xF;

    /* Clear I/O configuration */
    BIO_SFR_SYNC_BYPASS = 0;
    BIO_SFR_IO_OE_INV = 0;
    BIO_SFR_IO_O_INV = 0;
    BIO_SFR_IO_I_INV = 0;

    /* Clear IRQ masks */
    BIO_SFR_IRQMASK_0 = 0;
    BIO_SFR_IRQMASK_1 = 0;
    BIO_SFR_IRQMASK_2 = 0;
    BIO_SFR_IRQMASK_3 = 0;
    BIO_SFR_IRQ_EDGE = 0;

    /* Sanity check: read CFGINFO */
    uint32_t info = BIO_SFR_CFGINFO;
    uint32_t version = info & 0xFF;
    uint32_t cores = (info >> 8) & 0xFF;
    uint32_t ram = (info >> 16) & 0xFFFF;

    if (version != BIO_CFGINFO_VERSION || cores != BIO_CFGINFO_CORES
        || ram != BIO_CFGINFO_RAM_SIZE) {
        return -1;
    }

    return 0;
}
/** @brief Load a byte-oriented program into a BIO core instruction memory.
 *  @param[in] core Core index (0-3).
 *  @param[in] code Program bytes (little-endian).
 *  @param[in] len Program length in bytes.
 *  @return 0 on success, -1 if readback verification fails.
 *  @req REQ-DABAO-BIO-0002 */
int bio_load_code(uint32_t core, const uint8_t *code, uint32_t len)
{
    SEVS_REQUIRE_NOT_NULL(code);
    SEVS_ASSERT(core < 4);
    SEVS_ASSERT(len <= BIO_IMEM_SIZE);
    if (core >= 4 || len == 0 || len > BIO_IMEM_SIZE) return -1;
    volatile uint32_t *imem = bio_imem(core);

    /* Park the core before its program is replaced */
    bio_park(1u << core, 1);
    uint32_t i;
    uint32_t full_words = len / 4;
    uint32_t remainder = len % 4;

    /* Write full 32-bit words */
    for (i = 0; i < full_words; i++) {
        uint32_t word = (uint32_t)code[i * 4]
                      | ((uint32_t)code[i * 4 + 1] << 8)
                      | ((uint32_t)code[i * 4 + 2] << 16)
                      | ((uint32_t)code[i * 4 + 3] << 24);
        imem[i] = word;
    }

    /* Handle any trailing bytes */
    if (remainder > 0) {
        uint32_t word = 0;
        uint32_t j;
        for (j = 0; j < remainder; j++) {
            word |= (uint32_t)code[full_words * 4 + j] << (j * 8);
        }
        imem[full_words] = word;
    }

    /* Verify: read back and compare */
    for (i = 0; i < full_words; i++) {
        uint32_t expected = (uint32_t)code[i * 4]
                          | ((uint32_t)code[i * 4 + 1] << 8)
                          | ((uint32_t)code[i * 4 + 2] << 16)
                          | ((uint32_t)code[i * 4 + 3] << 24);
        uint32_t readback = imem[i];
        if (readback != expected) {
            return -1;
        }
    }

    if (remainder > 0) {
        uint32_t expected = 0;
        uint32_t j;
        for (j = 0; j < remainder; j++) {
            expected |= (uint32_t)code[full_words * 4 + j] << (j * 8);
        }
        if (imem[full_words] != expected) {
            return -1;
        }
    }

    return 0;
}

/** @brief Load a word-oriented program into a BIO core instruction memory.
 *  @param[in] core Core index (0-3).
 *  @param[in] words Array of 32-bit instruction words.
 *  @param[in] num_words Number of words to load.
 *  @return 0 on success, -1 if readback verification fails.
 *  @req REQ-DABAO-BIO-0003 */
int bio_load_code_words(uint32_t core, const uint32_t *words, uint32_t num_words)
{
    SEVS_REQUIRE_NOT_NULL(words);
    SEVS_ASSERT(core < 4);
    SEVS_ASSERT(num_words <= BIO_IMEM_WORDS);
    if (core >= 4 || num_words == 0 || num_words > BIO_IMEM_WORDS) return -1;
    volatile uint32_t *imem = bio_imem(core);
    uint32_t i;

    /* as in bio_load_code */
    bio_park(1u << core, 1);

    /* Write words */
    for (i = 0; i < num_words; i++) {
        imem[i] = words[i];
    }

    /* Verify */
    for (i = 0; i < num_words; i++) {
        if (imem[i] != words[i]) {
            return -1;
        }
    }

    return 0;
}
/** @brief Set the clock divider for a BIO core.
 *  @param[in] core Core index (0-3).
 *  @param[in] div_int Integer part of divider.
 *  @param[in] div_frac Fractional part (0-255, units of 1/256).
 *  @req REQ-DABAO-BIO-0004 */
void bio_set_divider(uint32_t core, uint16_t div_int, uint8_t div_frac)
{
    SEVS_ASSERT(core <= 3);

    uint32_t val = BIO_QDIV(div_int, div_frac);

    switch (core & 3) {
    case 0: BIO_SFR_QDIV0 = val; break;
    case 1: BIO_SFR_QDIV1 = val; break;
    case 2: BIO_SFR_QDIV2 = val; break;
    case 3: BIO_SFR_QDIV3 = val; break;
    }

    /* Also clear any external clock setting for this core */
    bio_clear_extclk(core);
}

/* fclk / (div_int + div_frac / 256) without a 64 bit divide */
static uint32_t compute_freq(uint16_t div_int, uint8_t div_frac)
{
    SEVS_ASSERT(s_fclk_hz > 0);

    if (div_int == 0 && div_frac == 0) {
        return s_fclk_hz;
    }

    if (div_frac == 0) {
        /* Pure integer division, no overflow risk */
        return (s_fclk_hz + div_int / 2) / div_int;
    }

    /* Split the divide so it stays in 32 bits */
    uint32_t divisor = (uint32_t)div_int * 256 + (uint32_t)div_frac;
    uint32_t quotient = s_fclk_hz / divisor;
    uint32_t remainder = s_fclk_hz % divisor;
    /* remainder < divisor <= 16.7M, so remainder * 256 <= ~4.29G, fits in u32 */
    return quotient * 256 + (remainder * 256 + divisor / 2) / divisor;
}

/** @brief Set a BIO core clock divider to approximate the target frequency.
 *  @param[in] core Core index (0-3).
 *  @param[in] target_hz Desired output frequency in Hz.
 *  @return Actual frequency achieved after divider rounding.
 *  @req REQ-DABAO-BIO-0005 */
uint32_t bio_set_target_freq(uint32_t core, uint32_t target_hz)
{
    SEVS_ASSERT(core <= 3);

    if (s_fclk_hz == 0) {
        return 0;
    }

    /* If target is at or above fclk, use bypass (no division) */
    if (target_hz >= s_fclk_hz) {
        bio_set_divider(core, 0, 0);
        return s_fclk_hz;
    }

    /* Integer division only for jitter-free output */
    uint32_t div_ideal = s_fclk_hz / target_hz;
    if (div_ideal < 1) div_ideal = 1;
    if (div_ideal > 65535) div_ideal = 65535;

    /* Try both floor and ceil to find closest match */
    uint16_t d1 = (uint16_t)div_ideal;
    uint16_t d2 = (div_ideal < 65535) ? (uint16_t)(div_ideal + 1) : d1;

    uint32_t f1 = compute_freq(d1, 0);
    uint32_t f2 = compute_freq(d2, 0);

    uint32_t err1 = (f1 > target_hz) ? (f1 - target_hz) : (target_hz - f1);
    uint32_t err2 = (f2 > target_hz) ? (f2 - target_hz) : (target_hz - f2);

    if (err1 <= err2) {
        bio_set_divider(core, d1, 0);
        return f1;
    } else {
        bio_set_divider(core, d2, 0);
        return f2;
    }
}

/** @brief Configure a BIO core to use an external clock from a BIO pin.
 *  @param[in] core Core index (0-3).
 *  @param[in] bio_pin BIO pin number (0-31) for clock input.
 *  @req REQ-DABAO-BIO-0006 */
void bio_set_extclk(uint32_t core, uint32_t bio_pin)
{
    SEVS_ASSERT(core <= 3);
    SEVS_ASSERT(bio_pin < 32);

    uint32_t c = core & 3;
    uint32_t p = bio_pin & 0x1F;

    /* Clear this core's divider */
    switch (c) {
    case 0: BIO_SFR_QDIV0 = 0; break;
    case 1: BIO_SFR_QDIV1 = 0; break;
    case 2: BIO_SFR_QDIV2 = 0; break;
    case 3: BIO_SFR_QDIV3 = 0; break;
    }

    /* Set the pin for this core's external clock, and enable it */
    uint32_t reg = BIO_SFR_EXTCLOCK;
    /* Clear the pin field for this core */
    uint32_t pin_shift = 4 + c * 5;
    reg &= ~(0x1FU << pin_shift);
    /* Set the new pin */
    reg |= (p << pin_shift);
    /* Enable external clock for this core */
    reg |= BIO_EXTCLK_USE(c);
    BIO_SFR_EXTCLOCK = reg;
}

/** @brief Disable external clock for a BIO core, reverting to internal divider.
 *  @param[in] core Core index (0-3).
 *  @req REQ-DABAO-BIO-0007 */
void bio_clear_extclk(uint32_t core)
{
    SEVS_ASSERT(core <= 3);

    uint32_t c = core & 3;
    uint32_t reg = BIO_SFR_EXTCLOCK;
    reg &= ~BIO_EXTCLK_USE(c);
    BIO_SFR_EXTCLOCK = reg;
}
/** @brief Start one or more BIO cores by bitmask.
 *  @param[in] core_mask Bitmask of cores to start (bit 0 = core 0, etc.).
 *  @req REQ-DABAO-BIO-0008 */
void bio_start_cores(uint32_t core_mask)
{
    SEVS_ASSERT((core_mask & 0xF) == core_mask);

    core_mask &= 0xF;

    /* Stop and park running cores first */
    uint32_t running = ctrl_enabled();
    if (running & ~core_mask) {
        bio_stop_cores(running & ~core_mask);
    }
    if (running & core_mask) {
        /* their FIFOs are cleared by the start anyway */
        ctrl_write(ctrl_enabled() & ~(running & core_mask));
        bio_park(running & core_mask, 0);
    }

    /* Read word 0 last so the first fetch is right */
    uint32_t c;
    for (c = 0; c < 4; c++) {
        if (core_mask & (1u << c)) {
            (void)bio_imem(c)[0];
        }
    }

    /* Enable, restart and reset the divider, then wait for it to land */
    ctrl_write(core_mask | (core_mask << 4) | (core_mask << 8));
}

/** @brief Stop one or more BIO cores by bitmask.
 *  @param[in] core_mask Bitmask of cores to stop.
 *  @req REQ-DABAO-BIO-0009 */
void bio_stop_cores(uint32_t core_mask)
{
    SEVS_ASSERT((core_mask & ~0xFu) == 0);

    core_mask &= 0xF;

    ctrl_write(ctrl_enabled() & ~core_mask);

    /* Park them so the next start is clean */
    bio_park(core_mask, 1);
}

/** @brief Stop all four BIO cores immediately.
 *  @req REQ-DABAO-BIO-0010 */
void bio_stop_all(void)
{
    ctrl_write(0x0);
    bio_park(0xFu, 1);
}
/* Set a pin's alternate function, 2 bits per pin, 8 pins per register */
static void set_pin_af(uint32_t bio_pin, uint32_t func)
{
    SEVS_ASSERT(bio_pin < 32);
    SEVS_ASSERT(func <= 3);

    volatile uint32_t *reg;
    uint32_t pin_in_reg;

    if (bio_pin < 8) {
        /* PB0-PB7 */
        reg = &IOX_CRAFSEL_BL;
        pin_in_reg = bio_pin;
    } else if (bio_pin < 16) {
        /* PB8-PB15 */
        reg = &IOX_CRAFSEL_BH;
        pin_in_reg = bio_pin - 8;
    } else if (bio_pin < 24) {
        /* PC0-PC7 */
        reg = &IOX_CRAFSEL_CL;
        pin_in_reg = bio_pin - 16;
    } else if (bio_pin < 32) {
        /* PC8-PC15 */
        reg = &IOX_CRAFSEL_CH;
        pin_in_reg = bio_pin - 24;
    } else {
        return;
    }

    uint32_t shift = pin_in_reg * 2;
    uint32_t val = *reg;
    val &= ~(0x3U << shift);           /* clear AF bits */
    val |= ((func & 0x3) << shift);    /* set new AF */
    *reg = val;
}

/** @brief Hand a GPIO pin to the BIO coprocessor via PIOSEL.
 *  @param[in] bio_pin BIO pin number (0-31).
 *  @req REQ-DABAO-BIO-0011 */
void bio_map_pin(uint32_t bio_pin)
{

    if (bio_pin >= 32) return;

    /* Step 1: Set pin alternate function to AF1 */
    set_pin_af(bio_pin, IOX_FUNC_AF1);

    /* Step 2: Set the PIOSEL bit to hand the pin to BIO */
    IOX_SFR_PIOSEL = IOX_SFR_PIOSEL | (1U << bio_pin);
}

/** @brief Return a BIO pin to normal GPIO control.
 *  @param[in] bio_pin BIO pin number (0-31).
 *  @req REQ-DABAO-BIO-0012 */
void bio_unmap_pin(uint32_t bio_pin)
{

    if (bio_pin >= 32) return;

    /* Clear the PIOSEL bit */
    IOX_SFR_PIOSEL = IOX_SFR_PIOSEL & ~(1U << bio_pin);

    /* Set pin back to GPIO function */
    set_pin_af(bio_pin, IOX_FUNC_GPIO);
}

/** @brief Map multiple pins to BIO by bitmask.
 *  @param[in] mask 32-bit mask of BIO pins to map.
 *  @req REQ-DABAO-BIO-0013 */
void bio_map_pins_mask(uint32_t mask)
{

    uint32_t i;
    for (i = 0; i < 32; i++) {
        if (mask & (1U << i)) {
            bio_map_pin(i);
        }
    }
}
/** @brief Drain a single BIO FIFO by reading it 16 times.
 *  @param[in] fifo FIFO index (0-3).
 *  @req REQ-DABAO-BIO-0014 */
void bio_fifo_drain(uint32_t fifo)
{
    SEVS_ASSERT(fifo <= 3);

    uint32_t i;
    for (i = 0; i < 16; i++) {
        (void)bio_fifo_pop(fifo);
    }
}

/** @brief Drain all four BIO FIFOs and reset their pointers.
 *  @req REQ-DABAO-BIO-0015 */
void bio_fifo_drain_all(void)
{

    bio_fifo_drain(0);
    bio_fifo_drain(1);
    bio_fifo_drain(2);
    bio_fifo_drain(3);
    BIO_SFR_FIFO_CLR = 0xF;
}
/** @brief Read the BIO hardware version from CFGINFO.
 *  @return Version byte from the CFGINFO register.
 *  @req REQ-DABAO-BIO-0016 */
uint32_t bio_get_version(void)
{

    return BIO_SFR_CFGINFO & 0xFF;
}

/** @brief Return the fclk value stored during bio_init.
 *  @return Core clock frequency in Hz, or 0 if not initialized.
 *  @req REQ-DABAO-BIO-0010 */
uint32_t bio_get_fclk(void)
{

    return s_fclk_hz;
}