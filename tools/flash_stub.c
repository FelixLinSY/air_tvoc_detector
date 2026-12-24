#include <stdint.h>

/*
 * Minimal PY32F002B SRAM Flasher Stub (runs at 0x20000000).
 * Protocol via params block at 0x20000380:
 *   cmd  : 1 = erase+program N pages (128B each) from buf (0x20000400) to dst_addr
 *          2 = erase N pages (128B each) at dst_addr
 *   dst  : 128-byte aligned flash address (0x08000000 .. 0x08005F80)
 *   npages: 1..16 (max 2048 bytes per call, buffer at 0x20000400..0x20000BFF)
 *   status: written by stub: 0x00000000 = OK, else error code
 */

#define RCC_CR          (*(volatile uint32_t *)0x40021000u)
#define RCC_ICSCR       (*(volatile uint32_t *)0x40021004u)
#define RCC_CFGR        (*(volatile uint32_t *)0x40021008u)
#define IWDG_KR         (*(volatile uint32_t *)0x40003000u)
#define GPIOA_BSRR      (*(volatile uint32_t *)0x50000018u)

#define FLASH_ACR       (*(volatile uint32_t *)0x40022000u)
#define FLASH_KEYR      (*(volatile uint32_t *)0x40022008u)
#define FLASH_SR        (*(volatile uint32_t *)0x40022010u)
#define FLASH_CR        (*(volatile uint32_t *)0x40022014u)

#define FLASH_TS0       (*(volatile uint32_t *)0x40022100u)
#define FLASH_TS1       (*(volatile uint32_t *)0x40022104u)
#define FLASH_TS2P      (*(volatile uint32_t *)0x40022108u)
#define FLASH_TPS3      (*(volatile uint32_t *)0x4002210Cu)
#define FLASH_TS3       (*(volatile uint32_t *)0x40022110u)
#define FLASH_PERTPE    (*(volatile uint32_t *)0x40022114u)
#define FLASH_SMERTPE   (*(volatile uint32_t *)0x40022118u)
#define FLASH_PRGTPE    (*(volatile uint32_t *)0x4002211Cu)
#define FLASH_PRETPE    (*(volatile uint32_t *)0x40022120u)

#define FLASH_CR_PG     (1u << 0)
#define FLASH_CR_PER    (1u << 1)
#define FLASH_CR_PGSTRT (1u << 19)
#define FLASH_CR_LOCK   (1u << 31)

#define FLASH_SR_EOP     (1u << 0)
#define FLASH_SR_WRPERR  (1u << 4)
#define FLASH_SR_OPTVERR (1u << 15)
#define FLASH_SR_BSY     (1u << 16)
#define FLASH_SR_CLEAR   (FLASH_SR_EOP | FLASH_SR_WRPERR | FLASH_SR_OPTVERR)

typedef struct {
    uint32_t cmd;
    uint32_t dst_addr;
    uint32_t npages;
    uint32_t status;
    uint32_t last_sr;
} flash_param_t;

#define PARAMS ((volatile flash_param_t *)0x20000380u)
#define BUF    ((const uint32_t *)0x20000400u)

static uint32_t wait_ready(void) {
    uint32_t guard = 2000000u;
    while ((FLASH_SR & FLASH_SR_BSY) && guard--) {
        IWDG_KR = 0xAAAAu;
    }
    uint32_t sr = FLASH_SR;
    PARAMS->last_sr = sr;
    FLASH_SR = FLASH_SR_CLEAR;
    if (guard == 0u) return 0xE1u;
    if (sr & (FLASH_SR_WRPERR | FLASH_SR_OPTVERR)) return 0xE2u;
    return 0u;
}

__attribute__((section(".text.entry"), naked))
void _entry(void) {
    __asm volatile (
        "cpsid i\n"
        "ldr r0, =0x20000370\n"
        "mov sp, r0\n"
        "bl flash_run\n"
        "bkpt #0\n"
        "b .\n"
    );
}

void flash_run(void) {
    IWDG_KR = 0xAAAAu;
    /* Keep board power latch HIGH during flashing */
    GPIOA_BSRR = (1u << 5);

    /* Ensure 24 MHz HSI and official 24 MHz flash timing registers */
    uint32_t trim = *(volatile uint16_t *)0x1FFF0100u;
    RCC_ICSCR = (RCC_ICSCR & 0xFFFF0000u) | trim;
    RCC_CR = (RCC_CR & ~(7u << 11)) | (1u << 8);
    while ((RCC_CR & (1u << 10)) == 0u) { }
    RCC_CFGR = 0u;
    FLASH_ACR = 0u;

    /* Validate target range strictly within Main Flash (0x08000000 .. 0x08005FFF) */
    uint32_t addr   = PARAMS->dst_addr;
    uint32_t npages = PARAMS->npages;
    uint32_t cmd    = PARAMS->cmd;
    if ((addr < 0x08000000u) || (addr & 0x7Fu) || (npages == 0u) || (npages > 16u) ||
        (addr + npages * 128u > 0x08006000u)) {
        PARAMS->status = 0xE0u;
        return;
    }

    /* Unlock Main Flash */
    if (FLASH_CR & FLASH_CR_LOCK) {
        FLASH_KEYR = 0x45670123u;
        FLASH_KEYR = 0xCDEF89ABu;
    }
    if (FLASH_CR & FLASH_CR_LOCK) {
        PARAMS->status = 0xE3u;
        return;
    }

    /* Apply exact 24 MHz flash timing parameters (verified from live chip & Puya HAL) */
    FLASH_TS0     = 0x000000B4u;
    FLASH_TS1     = 0x000001B0u;
    FLASH_TS2P    = 0x000000B4u;
    FLASH_TPS3    = 0x000006C0u;
    FLASH_TS3     = 0x000000B4u;
    FLASH_PERTPE  = 0x00014820u;
    FLASH_SMERTPE = 0x00014820u;
    FLASH_PRGTPE  = 0x00005DC0u;
    FLASH_PRETPE  = 0x000012C0u;

    uint32_t err = wait_ready();
    if (err != 0u) {
        PARAMS->status = err;
        FLASH_CR |= FLASH_CR_LOCK;
        return;
    }

    const uint32_t *src = BUF;
    for (uint32_t p = 0; p < npages; p++) {
        uint32_t page_addr = addr + p * 128u;
        IWDG_KR = 0xAAAAu;

        /* 1. Erase 128-byte page */
        FLASH_CR |= FLASH_CR_PER;
        *(volatile uint32_t *)page_addr = 0xFFu;
        err = wait_ready();
        FLASH_CR &= ~FLASH_CR_PER;
        if (err != 0u) {
            PARAMS->status = 0x100u | err;
            break;
        }

        if (cmd == 1u) {
            /* 2. Program 128-byte page (32 words, assert PGSTRT before 32nd word) */
            FLASH_CR |= FLASH_CR_PG;
            volatile uint32_t *dst = (volatile uint32_t *)page_addr;
            for (uint32_t i = 0; i < 32u; i++) {
                if (i == 31u) {
                    FLASH_CR |= FLASH_CR_PGSTRT;
                }
                dst[i] = src[i];
            }
            err = wait_ready();
            FLASH_CR &= ~FLASH_CR_PG;
            if (err != 0u) {
                PARAMS->status = 0x200u | err;
                break;
            }

            /* 3. Verify programmed words */
            for (uint32_t i = 0; i < 32u; i++) {
                if (dst[i] != src[i]) {
                    PARAMS->status = 0x300u | i;
                    err = 1u;
                    break;
                }
            }
            if (err != 0u) break;
            src += 32u;
        }
    }

    FLASH_CR |= FLASH_CR_LOCK;
    if (err == 0u) {
        PARAMS->status = 0u;
    }
}
