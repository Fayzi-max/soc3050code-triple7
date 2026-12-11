/*
 * servo.h - four hobby servos on TIM1's four PWM channels     (team Triple 7)
 *
 *   PA8   TIM1_CH1  AF2   base
 *   PA9   TIM1_CH2  AF2   shoulder
 *   PA10  TIM1_CH3  AF2   elbow
 *   PA11  TIM1_CH4  AF2   gripper
 *
 * TIM1 counts microseconds (PSC 47 at 48 MHz) over a 20 ms frame (ARR 19999):
 * 50 Hz, the frame every hobby servo expects.  CCRx = pulse width in us.
 * TIM1 is chosen because TIM3 already belongs to the buzzer (beep.c) and
 * TIM14 to the profiler (prof.c); it is the only free 4-channel timer.
 *
 * ONE WRITER: only the APP task calls servo_write(), right after app_step().
 */
#ifndef SERVO_H
#define SERVO_H

#include <stdint.h>

#define SERVO_COUNT     4u
#define SERVO_FRAME_US  20000u

void servo_init(const uint16_t *pulse_us);              /* initial pulses, us */
void servo_write(const uint16_t *pulse_us);             /* SERVO_COUNT of them */

#endif
