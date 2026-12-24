#ifndef PY32F002B_REG_H
#define PY32F002B_REG_H

#include <stdint.h>

#define __IO volatile
#define __I  volatile const

/* ==================== Core Peripherals (Cortex-M0+) ==================== */
typedef struct {
    __IO uint32_t CTRL;
    __IO uint32_t LOAD;
    __IO uint32_t VAL;
    __I  uint32_t CALIB;
} SysTick_Type;

#define SysTick            ((SysTick_Type *)0xE000E010u)
#define NVIC_ISER          (*(volatile uint32_t *)0xE000E100u)
#define NVIC_ICER          (*(volatile uint32_t *)0xE000E180u)
#define NVIC_ICPR          (*(volatile uint32_t *)0xE000E280u)
#define SCB_VTOR           (*(volatile uint32_t *)0xE000ED08u)

#define TIM14_IRQn         19u
#define USART1_IRQn        27u

static inline void nvic_enable_irq(uint32_t irqn) {
    NVIC_ICPR = (1u << irqn);
    NVIC_ISER = (1u << irqn);
}

static inline void __disable_irq(void) { __asm volatile ("cpsid i" ::: "memory"); }
static inline void __enable_irq(void)  { __asm volatile ("cpsie i" ::: "memory"); }
static inline void __wfi(void)         { __asm volatile ("wfi"); }

/* ==================== RCC (0x40021000) ==================== */
typedef struct {
    __IO uint32_t CR;       /* 0x00 */
    __IO uint32_t ICSCR;    /* 0x04 */
    __IO uint32_t CFGR;     /* 0x08 */
    uint32_t      RES0[3];  /* 0x0C..0x14 */
    __IO uint32_t CIER;     /* 0x18 */
    __IO uint32_t CIFR;     /* 0x1C */
    __IO uint32_t CICR;     /* 0x20 */
    __IO uint32_t IOPRSTR;  /* 0x24 */
    __IO uint32_t AHBRSTR;  /* 0x28 */
    __IO uint32_t APBRSTR1; /* 0x2C */
    __IO uint32_t APBRSTR2; /* 0x30 */
    __IO uint32_t IOPENR;   /* 0x34 */
    __IO uint32_t AHBENR;   /* 0x38 */
    __IO uint32_t APBENR1;  /* 0x3C */
    __IO uint32_t APBENR2;  /* 0x40 */
} RCC_TypeDef;

#define RCC                ((RCC_TypeDef *)0x40021000u)
#define RCC_IOPENR_GPIOAEN (1u << 0)
#define RCC_IOPENR_GPIOBEN (1u << 1)
#define RCC_IOPENR_GPIOCEN (1u << 2)
#define RCC_APBENR2_SYSCFGEN (1u << 0)
#define RCC_APBENR2_TIM1EN   (1u << 11)
#define RCC_APBENR2_USART1EN (1u << 14)
#define RCC_APBENR2_TIM14EN  (1u << 15)
#define RCC_APBENR2_ADCEN    (1u << 20)

/* Factory trim addresses (24 MHz HSI) */
#define FACTORY_HSI24_TRIM (*(volatile uint16_t *)0x1FFF0100u)
#define FACTORY_LSI_TRIM   (*(volatile uint16_t *)0x1FFF0144u)

/* ==================== GPIO (0x50000000) ==================== */
typedef struct {
    __IO uint32_t MODER;    /* 0x00 */
    __IO uint32_t OTYPER;   /* 0x04 */
    __IO uint32_t OSPEEDR;  /* 0x08 */
    __IO uint32_t PUPDR;    /* 0x0C */
    __IO uint32_t IDR;      /* 0x10 */
    __IO uint32_t ODR;      /* 0x14 */
    __IO uint32_t BSRR;     /* 0x18 */
    __IO uint32_t LCKR;     /* 0x1C */
    __IO uint32_t AFRL;     /* 0x20 */
    __IO uint32_t AFRH;     /* 0x24 */
    __IO uint32_t BRR;      /* 0x28 */
} GPIO_TypeDef;

#define GPIOA              ((GPIO_TypeDef *)0x50000000u)
#define GPIOB              ((GPIO_TypeDef *)0x50000400u)
#define GPIOC              ((GPIO_TypeDef *)0x50000800u)

#define GPIO_MODE_INPUT    0u
#define GPIO_MODE_OUTPUT   1u
#define GPIO_MODE_AF       2u
#define GPIO_MODE_ANALOG   3u

#define GPIO_PUPD_NONE     0u
#define GPIO_PUPD_UP       1u
#define GPIO_PUPD_DOWN     2u

static inline void gpio_config(GPIO_TypeDef *port, uint32_t pin, uint32_t mode, uint32_t pupd, uint32_t af) {
    uint32_t shift2 = pin * 2u;
    uint32_t shift4 = (pin & 7u) * 4u;
    port->MODER   = (port->MODER   & ~(3u << shift2)) | ((mode & 3u) << shift2);
    port->OTYPER &= ~(1u << pin);
    port->OSPEEDR = (port->OSPEEDR & ~(3u << shift2)) | (2u << shift2);
    port->PUPDR   = (port->PUPDR   & ~(3u << shift2)) | ((pupd & 3u) << shift2);
    if (pin < 8u) {
        port->AFRL = (port->AFRL & ~(0xFu << shift4)) | ((af & 0xFu) << shift4);
    } else {
        port->AFRH = (port->AFRH & ~(0xFu << shift4)) | ((af & 0xFu) << shift4);
    }
}

/* ==================== USART1 (0x40013800) ==================== */
typedef struct {
    __IO uint32_t SR;       /* 0x00 */
    __IO uint32_t DR;       /* 0x04 */
    __IO uint32_t BRR;      /* 0x08 */
    __IO uint32_t CR1;      /* 0x0C */
    __IO uint32_t CR2;      /* 0x10 */
    __IO uint32_t CR3;      /* 0x14 */
} USART_TypeDef;

#define USART1             ((USART_TypeDef *)0x40013800u)
#define USART_SR_RXNE      (1u << 5)
#define USART_SR_TC        (1u << 6)
#define USART_SR_TXE       (1u << 7)
#define USART_CR1_RE       (1u << 2)
#define USART_CR1_TE       (1u << 3)
#define USART_CR1_RXNEIE   (1u << 5)
#define USART_CR1_UE       (1u << 13)

/* ==================== ADC1 (0x40012400) ==================== */
typedef struct {
    __IO uint32_t ISR;      /* 0x00 */
    __IO uint32_t IER;      /* 0x04 */
    __IO uint32_t CR;       /* 0x08 */
    __IO uint32_t CFGR1;    /* 0x0C */
    __IO uint32_t CFGR2;    /* 0x10 */
    __IO uint32_t SMPR;     /* 0x14 */
    uint32_t      RES1[2];  /* 0x18..0x1C */
    __IO uint32_t TR;       /* 0x20 */
    uint32_t      RES2;     /* 0x24 */
    __IO uint32_t CHSELR;   /* 0x28 */
    uint32_t      RES3[5];  /* 0x2C..0x3C */
    __IO uint32_t DR;       /* 0x40 */
    __IO uint32_t CCSR;     /* 0x44 */
} ADC_TypeDef;

#define ADC1               ((ADC_TypeDef *)0x40012400u)
#define ADC1_CCR           (*(volatile uint32_t *)0x40012708u)
#define ADC_ISR_EOC        (1u << 2)
#define ADC_CR_ADEN        (1u << 0)
#define ADC_CR_ADDIS       (1u << 1)
#define ADC_CR_ADSTART     (1u << 2)
#define ADC_CR_ADCAL       (1u << 31)
#define ADC_CCR_VREFEN     (1u << 22)

/* ==================== TIM1 (0x40012C00) & TIM14 (0x40002000) ==================== */
typedef struct {
    __IO uint32_t CR1;      /* 0x00 */
    __IO uint32_t CR2;      /* 0x04 */
    __IO uint32_t SMCR;     /* 0x08 */
    __IO uint32_t DIER;     /* 0x0C */
    __IO uint32_t SR;       /* 0x10 */
    __IO uint32_t EGR;      /* 0x14 */
    __IO uint32_t CCMR1;    /* 0x18 */
    __IO uint32_t CCMR2;    /* 0x1C */
    __IO uint32_t CCER;     /* 0x20 */
    __IO uint32_t CNT;      /* 0x24 */
    __IO uint32_t PSC;      /* 0x28 */
    __IO uint32_t ARR;      /* 0x2C */
    __IO uint32_t RCR;      /* 0x30 */
    __IO uint32_t CCR1;     /* 0x34 */
    __IO uint32_t CCR2;     /* 0x38 */
    __IO uint32_t CCR3;     /* 0x3C */
    __IO uint32_t CCR4;     /* 0x40 */
    __IO uint32_t BDTR;     /* 0x44 */
} TIM_TypeDef;

#define TIM1               ((TIM_TypeDef *)0x40012C00u)
#define TIM14              ((TIM_TypeDef *)0x40002000u)

/* ==================== IWDG (0x40003000) ==================== */
typedef struct {
    __IO uint32_t KR;       /* 0x00 */
    __IO uint32_t PR;       /* 0x04 */
    __IO uint32_t RLR;      /* 0x08 */
    __IO uint32_t SR;       /* 0x0C */
} IWDG_TypeDef;

#define IWDG               ((IWDG_TypeDef *)0x40003000u)

static inline void iwdg_init_4s(void) {
    IWDG->KR  = 0x5555u;
    IWDG->PR  = 3u;     /* /32 on ~32 kHz LSI -> ~1 kHz */
    IWDG->RLR = 4000u;  /* ~4 seconds */
    IWDG->KR  = 0xAAAAu;
    IWDG->KR  = 0xCCCCu;
}

static inline void iwdg_feed(void) {
    IWDG->KR = 0xAAAAu;
}

#endif /* PY32F002B_REG_H */
