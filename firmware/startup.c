#include "py32f002b_reg.h"

extern uint32_t _estack;
extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss;

extern int main(void);

void Reset_Handler(void);
void Default_Handler(void) {
    while (1) { }
}

void NMI_Handler(void)        __attribute__((weak, alias("Default_Handler")));
void HardFault_Handler(void)  __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void)        __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void)     __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void)    __attribute__((weak, alias("Default_Handler")));
void TIM14_IRQHandler(void)   __attribute__((weak, alias("Default_Handler")));
void USART1_IRQHandler(void)  __attribute__((weak, alias("Default_Handler")));

__attribute__((section(".isr_vector"), used))
const uint32_t g_pfnVectors[48] = {
    (uint32_t)&_estack,          /*  0: Initial SP */
    (uint32_t)Reset_Handler,     /*  1: Reset */
    (uint32_t)NMI_Handler,       /*  2: NMI */
    (uint32_t)HardFault_Handler, /*  3: HardFault */
    0, 0, 0, 0, 0, 0, 0,         /*  4..10: Reserved */
    (uint32_t)SVC_Handler,       /* 11: SVCall */
    0, 0,                        /* 12..13: Reserved */
    (uint32_t)PendSV_Handler,    /* 14: PendSV */
    (uint32_t)SysTick_Handler,   /* 15: SysTick */
    /* External IRQs 0..31 */
    0, 0, 0,                     /* IRQ 0..2 */
    (uint32_t)Default_Handler,   /* IRQ 3: FLASH */
    (uint32_t)Default_Handler,   /* IRQ 4: RCC */
    (uint32_t)Default_Handler,   /* IRQ 5: EXTI0_1 */
    (uint32_t)Default_Handler,   /* IRQ 6: EXTI2_3 */
    (uint32_t)Default_Handler,   /* IRQ 7: EXTI4_15 */
    0, 0, 0, 0,                  /* IRQ 8..11 */
    (uint32_t)Default_Handler,   /* IRQ 12: ADC_COMP */
    (uint32_t)Default_Handler,   /* IRQ 13: TIM1_BRK_UP_TRG_COM */
    (uint32_t)Default_Handler,   /* IRQ 14: TIM1_CC */
    0, 0,                        /* IRQ 15..16 */
    (uint32_t)Default_Handler,   /* IRQ 17: LPTIM1 */
    0,                           /* IRQ 18 */
    (uint32_t)TIM14_IRQHandler,  /* IRQ 19: TIM14 */
    0, 0, 0,                     /* IRQ 20..22 */
    (uint32_t)Default_Handler,   /* IRQ 23: I2C1 */
    0,                           /* IRQ 24 */
    (uint32_t)Default_Handler,   /* IRQ 25: SPI1 */
    0,                           /* IRQ 26 */
    (uint32_t)USART1_IRQHandler, /* IRQ 27: USART1 */
    0, 0, 0, 0                   /* IRQ 28..31 */
};

static void system_clock_init_24mhz(void) {
    /* Load factory 24 MHz HSI calibration (matches stock SystemInit 0x0800244C) */
    uint32_t icscr = RCC->ICSCR;
    icscr = (icscr & 0xFFFF0000u) | (uint32_t)FACTORY_HSI24_TRIM;
    icscr = (icscr & 0xFE00FFFFu) | (((uint32_t)FACTORY_LSI_TRIM & 0x1FFu) << 16);
    RCC->ICSCR = icscr;

    /* HSI ON, HSIDIV = /1 (24 MHz), SYSCLK = HSI, HPRE = /1, PPRE = /1 */
    RCC->CR = (RCC->CR & ~(7u << 11)) | (1u << 8);
    while ((RCC->CR & (1u << 10)) == 0u) { }
    RCC->CFGR = 0u;
    SCB_VTOR = 0x08000000u;
}

void Reset_Handler(void) {
    /* Copy .data from Flash to SRAM */
    uint32_t *src = &_sidata;
    uint32_t *dst = &_sdata;
    while (dst < &_edata) {
        *dst++ = *src++;
    }
    /* Zero .bss */
    dst = &_sbss;
    while (dst < &_ebss) {
        *dst++ = 0u;
    }

    system_clock_init_24mhz();
    (void)main();
    while (1) { }
}
