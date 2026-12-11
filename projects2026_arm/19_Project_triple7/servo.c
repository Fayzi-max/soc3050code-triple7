/*
 * servo.c - TIM1 as a 4-channel, 50 Hz servo PWM generator   (team Triple 7)
 *
 * Register facts used here (checked against stm32c031xx.h):
 *   RCC->APBENR2  TIM1EN            clock gate
 *   GPIOA AFR[1]  AF2 on PA8..PA11  TIM1_CH1..CH4 (datasheet AF table)
 *   TIM1->PSC     47                48 MHz / 48 = 1 MHz: one count per us
 *   TIM1->ARR     19999             20 ms frame
 *   TIM1->CCMR1   OC1M/OC2M = 110   PWM mode 1, OC1PE/OC2PE preload
 *   TIM1->CCMR2   OC3M/OC4M = 110   PWM mode 1, OC3PE/OC4PE preload
 *   TIM1->CCER    CC1E..CC4E        drive the pins
 *   TIM1->BDTR    MOE               ADVANCED timer only: outputs stay off
 *                                   until Main Output Enable is set - the
 *                                   classic "TIM1 PWM does nothing" trap
 *   TIM1->EGR     UG                load PSC/ARR/CCR preloads now
 *
 * Preload (OCxPE) means a new pulse width takes effect at the next frame
 * boundary, never in the middle of a pulse: no glitch pulses to the servo.
 */
#include "stm32c031xx.h"
#include "gpio.h"
#include "servo.h"

#define AF_TIM1   2u
#define PWM1      6u          /* OCxM = 0b110: high while CNT < CCRx */

static const uint8_t pins[SERVO_COUNT] = { 8u, 9u, 10u, 11u };

void servo_init(const uint16_t *pulse_us)
{
    RCC->IOPENR  |= RCC_IOPENR_GPIOAEN;
    RCC->APBENR2 |= RCC_APBENR2_TIM1EN;              /* clock gate, first   */
    for (uint32_t i = 0; i < SERVO_COUNT; i++) { pin_af(GPIOA, pins[i], AF_TIM1); }

    TIM1->CR1  = 0;
    TIM1->PSC  = SystemCoreClock / 1000000u - 1u;   /* 47: 1 count per us  */
    TIM1->ARR  = SERVO_FRAME_US - 1u;               /* 19999: 20 ms        */

    TIM1->CCMR1 = (PWM1 << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE
                | (PWM1 << TIM_CCMR1_OC2M_Pos) | TIM_CCMR1_OC2PE;
    TIM1->CCMR2 = (PWM1 << TIM_CCMR2_OC3M_Pos) | TIM_CCMR2_OC3PE
                | (PWM1 << TIM_CCMR2_OC4M_Pos) | TIM_CCMR2_OC4PE;
    servo_write(pulse_us);

    TIM1->CCER  = TIM_CCER_CC1E | TIM_CCER_CC2E | TIM_CCER_CC3E | TIM_CCER_CC4E;
    TIM1->BDTR |= TIM_BDTR_MOE;                     /* advanced timer: ON  */
    TIM1->CR1  |= TIM_CR1_ARPE;
    TIM1->EGR   = TIM_EGR_UG;                       /* load the preloads   */
    TIM1->SR    = 0;
    TIM1->CR1  |= TIM_CR1_CEN;
}

void servo_write(const uint16_t *pulse_us)
{
    TIM1->CCR1 = pulse_us[0];
    TIM1->CCR2 = pulse_us[1];
    TIM1->CCR3 = pulse_us[2];
    TIM1->CCR4 = pulse_us[3];
}

