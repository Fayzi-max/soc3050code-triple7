/*
 * app.h - the plug-in interface for team Triple 7's project: ARM4, a
 *         joystick-controlled 4-joint robot arm with teach-and-replay.
 *
 *   Kaipov Azamat     U2310129
 *   Karimov Fayzulloh U2310134
 *
 * The template (Main.c) owns the hardware, the tasks, the locks and the
 * watchdog.  app.c owns the arm's state and nothing else.  It is called from
 * three places, always under app_lock, so no two of these run at once:
 *
 *   app_init()        once, before the scheduler starts
 *   app_step()        from the APP task every APP_PERIOD_MS: joint motion,
 *                     limits, the teach/replay state machine, pulse widths
 *   app_draw()        from the DISPLAY task: arm side view + base dial + HUD
 *   app_telemetry()   from the TELEMETRY task: one "ROBO,..." frame body
 *
 * app.c touches no register.  It computes a servo pulse width (us) per joint;
 * the APP task copies those into TIM1's compare registers through servo.c
 * right after app_step() (one writer for TIM1: the APP task).
 *
 * CONTROLS
 *   stick X / Y   JOG mode A: base (X), shoulder (Y)
 *                 JOG mode B: gripper (X), elbow (Y)
 *   SEL (press)   switch mode A <-> B
 *   knob          joint speed, 30 .. 180 deg/s
 *   A (press)     record the current pose as a waypoint (max APP_WP_MAX)
 *   A (hold 1 s)  clear all waypoints
 *   B (press)     replay the waypoints in a loop / stop replay;
 *                 with no waypoints: drive smoothly to the HOME pose
 */
#ifndef APP_H
#define APP_H

#include <stddef.h>
#include <stdint.h>
#include "pad.h"

#define APP_NAME       "arm4"      /* banner, and the telemetry frame name   */
#define APP_PERIOD_MS  20u         /* app_step() rate: 50 Hz                  */

/* ---- the arm ------------------------------------------------------------ */
enum { J_BASE = 0, J_SHOULDER, J_ELBOW, J_GRIP, J_COUNT };

/* All angles in centidegrees (1/100 degree, integer): 9000 = 90.00 deg. */
#define APP_WP_MAX       8u        /* recorded poses                          */
#define APP_SPEED_MIN    3000      /* cdeg/s at knob 0     (30 deg/s)         */
#define APP_SPEED_MAX    18000     /* cdeg/s at knob 1000  (180 deg/s)        */
#define APP_CLEAR_MS     1000u     /* hold A this long to clear the waypoints */
#define APP_DWELL_MS     400u      /* pause at each waypoint during replay    */

/* Servo pulse for 0 and 180 degrees.  Wokwi documents no range (lesson 06,
 * Lab Part 4); 544..2400 us is the Arduino Servo default it follows. */
#define SERVO_MIN_US     544u
#define SERVO_MAX_US     2400u

enum { MODE_JOG_A = 0, MODE_JOG_B = 1 };
enum { RUN_JOG = 0, RUN_PLAY = 1, RUN_HOME = 2 };

typedef struct {
    int32_t  ang[J_COUNT];             /* current joint angles, cdeg          */
    uint16_t pulse_us[J_COUNT];        /* what the servos are told, us        */
    int32_t  wp[APP_WP_MAX][J_COUNT];  /* recorded poses, cdeg                */
    uint32_t wp_count;                 /* how many are valid                  */
    uint32_t wp_index;                 /* replay: the one we are heading to   */
    uint32_t dwell_ms;                 /* replay: time left at this waypoint  */
    int32_t  seg_from[J_COUNT];        /* move: the pose it started from      */
    int32_t  seg_len;                  /* move: largest joint travel, cdeg    */
    int32_t  seg_pos;                  /* move: travelled so far, 0..seg_len  */
    uint8_t  seg_active;               /* a move is under way                 */
    int32_t  jog_rem[2];               /* jog: fractional remainder, x and y  */
    uint32_t a_held_ms;                /* how long A has been held            */
    uint8_t  a_cleared;                /* the current A hold already cleared  */
    uint8_t  mode;                     /* MODE_JOG_A / MODE_JOG_B             */
    uint8_t  run;                      /* RUN_JOG / RUN_PLAY / RUN_HOME       */
    uint32_t speed;                    /* cdeg/s, from the knob               */
    uint32_t limit_hits;               /* times a joint was stopped at a limit*/
    uint32_t laps;                     /* completed replay loops              */
    uint32_t time_ms;
} app_state_t;

/* Joint limits and home pose, cdeg - shared with the host tests. */
extern const int32_t app_jmin[J_COUNT];
extern const int32_t app_jmax[J_COUNT];
extern const int32_t app_home[J_COUNT];

void app_init(uint32_t seed);
void app_step(uint32_t dt_ms, const pad_t *pad);
void app_draw(void);
int  app_telemetry(char *body, size_t n);

/* cdeg (0..18000) -> servo pulse in us.  Pure, so the tests can check it. */
uint16_t app_angle_to_us(int32_t cdeg);

/* ---- provided BY THE PLATFORM, called by the app ------------------------ */
void app_sound(uint32_t hz, uint32_t ms);     /* a tone; returns at once     */

/* ---- read-only view for tests, the shell and the servo driver ----------- */
const app_state_t *app_state(void);

#endif
