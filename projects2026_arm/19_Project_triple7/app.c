/*
 * app.c - ARM4: a joystick-controlled 4-joint robot arm with teach-and-replay
 *         Team Triple 7 - Kaipov Azamat (U2310129), Karimov Fayzulloh (U2310134)
 *
 * Four hobby servos - base, shoulder, elbow, gripper - jogged with the
 * joystick, speed set by the knob.  Poses can be recorded with A and played
 * back in a loop with B (a "teach pendant", as on an industrial arm).
 *
 * The same shape as the template's demo:
 *   state      one struct (app_state_t), all integers, printable and testable
 *   step       pure integer arithmetic driven only by dt_ms and the controls
 *   draw       reads the state, writes pixels, changes nothing
 *   telemetry  one line, "ROBO,...", for the station and the report
 *
 * Angles are centidegrees (1/100 deg) so the slowest jog (stick 1 %, knob 0:
 * 0.3 deg/s = 0.6 cdeg per 20 ms step) still moves - in whole degrees it
 * would truncate to zero, the fixed-point trap lesson 10 warns about.
 *
 * Pure C: host/test_app.c compiles this exact file with the PC's gcc.
 */
#include <stdio.h>
#include "oled.h"
#include "app.h"

/* ---- joint limits and home pose (cdeg) ----------------------------------
 *            base   shoulder  elbow   gripper
 * The elbow stops short of 0/180 so the forearm cannot fold into the upper
 * arm; the gripper's 10..90 deg is open..closed. */
const int32_t app_jmin[J_COUNT] = {     0,  1500,  2000,  1000 };
const int32_t app_jmax[J_COUNT] = { 18000, 16500, 16000,  9000 };
const int32_t app_home[J_COUNT] = {  9000,  9000,  9000,  1000 };

#define STICK_ABORT   30      /* |stick| above this during replay = operator override */
#define HUD_H         9

static app_state_t s;

const app_state_t *app_state(void) { return &s; }

static int32_t clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static int32_t iabs(int32_t v) { return v < 0 ? -v : v; }

uint16_t app_angle_to_us(int32_t cdeg)
{
    cdeg = clamp(cdeg, 0, 18000);
    return (uint16_t)(SERVO_MIN_US + (uint32_t)cdeg * (SERVO_MAX_US - SERVO_MIN_US) / 18000u);
}

static void update_pulses(void)
{
    for (int j = 0; j < J_COUNT; j++) { s.pulse_us[j] = app_angle_to_us(s.ang[j]); }
}

void app_init(uint32_t seed)
{
    (void)seed;                         /* the arm has no randomness          */
    for (int j = 0; j < J_COUNT; j++) { s.ang[j] = app_home[j]; }
    s.wp_count = s.wp_index = s.dwell_ms = 0;
    s.a_held_ms = 0;  s.a_cleared = 0;
    s.mode = MODE_JOG_A;
    s.run  = RUN_JOG;
    s.seg_active = 0;  s.seg_len = s.seg_pos = 0;
    s.jog_rem[0] = s.jog_rem[1] = 0;
    s.speed = (APP_SPEED_MIN + APP_SPEED_MAX) / 2;
    s.limit_hits = s.laps = s.time_ms = 0;
    update_pulses();
}

static int at_limit(int j) { return s.ang[j] == app_jmin[j] || s.ang[j] == app_jmax[j]; }

/* Jog one joint by `delta` cdeg, stopping at its limits.  A click only on the
 * step that ARRIVES at a limit, not on every step the stick keeps pushing -
 * and also when it lands on the limit exactly (the host test caught that). */
static void jog(int j, int32_t delta)
{
    if (delta == 0) { return; }
    int was = at_limit(j);
    s.ang[j] = clamp(s.ang[j] + delta, app_jmin[j], app_jmax[j]);
    if (!was && at_limit(j)) {
        s.limit_hits++;
        app_sound(220, 20);
    }
}

/* stick * speed * dt in units of 1/100000 cdeg, with the remainder carried to
 * the next step: 1 % stick at 30 deg/s is 0.6 cdeg a step, which plain
 * division would truncate to 0 forever (the host test caught that too). */
static int32_t jog_delta(int axis, int32_t stick, uint32_t dt_ms)
{
    int32_t num = stick * (int32_t)s.speed * (int32_t)dt_ms + s.jog_rem[axis];
    int32_t d = num / 100000;
    s.jog_rem[axis] = num - d * 100000;
    if (stick == 0) { s.jog_rem[axis] = 0; }
    return d;
}

/* Move every joint towards `target` along a STRAIGHT LINE in joint space, so
 * they all arrive on the same step: position = start + (target - start) *
 * travelled / length, with the longest joint travelling `step` cdeg a tick.
 * Interpolating from the start (not stepping from the current angle) means
 * no rounding error accumulates.  Returns 1 once the pose is reached. */
static int move_towards(const int32_t *target, int32_t step)
{
    if (!s.seg_active) {
        s.seg_len = 0;
        for (int j = 0; j < J_COUNT; j++) {
            s.seg_from[j] = s.ang[j];
            int32_t d = iabs(target[j] - s.ang[j]);
            if (d > s.seg_len) { s.seg_len = d; }
        }
        s.seg_pos = 0;
        s.seg_active = 1;
    }
    s.seg_pos += step;
    if (s.seg_pos >= s.seg_len) {
        for (int j = 0; j < J_COUNT; j++) { s.ang[j] = target[j]; }
        s.seg_active = 0;
        return 1;
    }
    for (int j = 0; j < J_COUNT; j++) {            /* |d * pos| < 18000^2 fits */
        s.ang[j] = s.seg_from[j] + (target[j] - s.seg_from[j]) * s.seg_pos / s.seg_len;
    }
    return 0;
}

static void set_run(uint8_t run)
{
    s.run = run;
    s.seg_active = 0;                              /* any move restarts from here */
}

static void handle_buttons(uint32_t dt_ms, const pad_t *pad)
{
    if (pad->pressed & PAD_SEL) {                  /* which joints the stick moves */
        s.mode ^= 1u;
        s.jog_rem[0] = s.jog_rem[1] = 0;
        app_sound(s.mode ? 990 : 660, 40);
    }

    /* A: press = record, hold = clear.  Only while jogging. */
    if (pad->pressed & PAD_A) {
        s.a_held_ms = 0;
        s.a_cleared = 0;
        if (s.run == RUN_JOG) {
            if (s.wp_count < APP_WP_MAX) {
                for (int j = 0; j < J_COUNT; j++) { s.wp[s.wp_count][j] = s.ang[j]; }
                s.wp_count++;
                app_sound(1320, 40);
            } else {
                app_sound(150, 120);               /* full: a low buzz          */
            }
        }
    }
    if (pad->down & PAD_A) {
        s.a_held_ms += dt_ms;
        if (s.a_held_ms >= APP_CLEAR_MS && !s.a_cleared) {
            s.wp_count = s.wp_index = 0;
            s.a_cleared = 1;
            if (s.run == RUN_PLAY) { set_run(RUN_JOG); }
            app_sound(330, 200);
        }
    } else {
        s.a_held_ms = 0;
    }

    /* B: start / stop replay; with nothing recorded, go home. */
    if (pad->pressed & PAD_B) {
        if (s.run != RUN_JOG) {
            set_run(RUN_JOG);
            app_sound(440, 60);
        } else if (s.wp_count > 0) {
            set_run(RUN_PLAY);
            s.wp_index = 0;
            s.dwell_ms = 0;
            app_sound(880, 60);
        } else {
            set_run(RUN_HOME);
            app_sound(880, 60);
        }
    }
}

void app_step(uint32_t dt_ms, const pad_t *pad)
{
    s.time_ms += dt_ms;
    s.speed = (uint32_t)(APP_SPEED_MIN
            + (int32_t)clamp(pad->knob, 0, 1000) * (APP_SPEED_MAX - APP_SPEED_MIN) / 1000);

    handle_buttons(dt_ms, pad);

    /* Operator override: touching the stick during replay or homing stops it
     * at once - the arm never fights the person holding the controls. */
    if (s.run != RUN_JOG && (iabs(pad->x) > STICK_ABORT || iabs(pad->y) > STICK_ABORT)) {
        set_run(RUN_JOG);
        app_sound(440, 60);
    }

    /* Largest move this step, cdeg: speed (cdeg/s) * dt.  Max 18000*20/1000 = 360. */
    int32_t step = (int32_t)(s.speed * dt_ms / 1000u);

    if (s.run == RUN_JOG) {
        /* stick -100..100 -> -step..step cdeg.  |100 * 18000 * 20| fits int32. */
        int32_t dx = jog_delta(0, pad->x, dt_ms);
        int32_t dy = jog_delta(1, pad->y, dt_ms);
        if (s.mode == MODE_JOG_A) {
            jog(J_BASE, -dx);                      /* stick right = turn right (cw from above) */
            jog(J_SHOULDER, dy);                   /* stick up = raise          */
        } else {
            jog(J_GRIP, dx);                       /* stick right = close       */
            jog(J_ELBOW, dy);                      /* stick up = lift forearm   */
        }
    } else if (s.run == RUN_HOME) {
        if (move_towards(app_home, step)) {
            set_run(RUN_JOG);
            app_sound(660, 60);
        }
    } else {                                       /* RUN_PLAY                  */
        if (s.dwell_ms > 0) {
            s.dwell_ms = s.dwell_ms > dt_ms ? s.dwell_ms - dt_ms : 0;
            if (s.dwell_ms == 0) {
                if (++s.wp_index >= s.wp_count) { s.wp_index = 0; s.laps++; }
            }
        } else if (move_towards(s.wp[s.wp_index], step)) {
            s.dwell_ms = APP_DWELL_MS;
            app_sound(1100, 25);
        }
    }

    update_pulses();
}

/* ============================================================================
 *  Drawing.  sin() for whole degrees from a quarter-wave table, Q14
 *  (16384 = 1.0): 182 bytes of flash, no floats, no libm.
 * ============================================================================ */
static const int16_t SIN_Q14[91] = {
        0,   286,   572,   857,  1143,  1428,  1713,  1997,  2280,  2563,
     2845,  3126,  3406,  3686,  3964,  4240,  4516,  4790,  5063,  5334,
     5604,  5872,  6138,  6402,  6664,  6924,  7182,  7438,  7692,  7943,
     8192,  8438,  8682,  8923,  9162,  9397,  9630,  9860, 10087, 10311,
    10531, 10749, 10963, 11174, 11381, 11585, 11786, 11982, 12176, 12365,
    12551, 12733, 12911, 13085, 13255, 13421, 13583, 13741, 13894, 14044,
    14189, 14330, 14466, 14598, 14726, 14849, 14968, 15082, 15191, 15296,
    15396, 15491, 15582, 15668, 15749, 15826, 15897, 15964, 16026, 16083,
    16135, 16182, 16225, 16262, 16294, 16322, 16344, 16362, 16374, 16382,
    16384
};

static int32_t isin(int32_t deg)
{
    deg %= 360;
    if (deg < 0) { deg += 360; }
    if (deg <= 90)  { return SIN_Q14[deg]; }
    if (deg <= 180) { return SIN_Q14[180 - deg]; }
    if (deg <= 270) { return -SIN_Q14[deg - 180]; }
    return -SIN_Q14[360 - deg];
}

static int32_t icos(int32_t deg) { return isin(deg + 90); }

/* End of a link of length len px from (x, y) pointing at deg (0 = right,
 * 90 = up on screen).  +8192 rounds the Q14 product. */
static void link_end(int x, int y, int len, int32_t deg, int *ex, int *ey)
{
    *ex = x + (int)((len * icos(deg) + 8192) >> 14);
    *ey = y - (int)((len * isin(deg) + 8192) >> 14);
}

#define SH_X   26          /* shoulder pivot, side view */
#define SH_Y   50
#define L1     20          /* upper arm, px             */
#define L2     17          /* forearm, px               */
#define DIAL_X 66          /* base dial, seen from above */
#define DIAL_Y 24
#define DIAL_R 10

void app_draw(void)
{
    /* HUD: mode and what the stick does, run state, waypoints */
    static const char *const run_name[3] = { "JOG ", "PLAY", "HOME" };
    oled_printf(0, 0, "%s %s", run_name[s.run], s.mode == MODE_JOG_A ? "A:BS/SH" : "B:GR/EL");
    oled_printf(92, 0, "WP%lu/%u", (unsigned long)s.wp_count, (unsigned)APP_WP_MAX);
    oled_hline(0, HUD_H - 1, OLED_W, OLED_ON);

    /* side view: floor, base block, upper arm, forearm, gripper jaws */
    oled_hline(2, 61, 78, OLED_ON);
    oled_fill_rect(SH_X - 6, SH_Y + 2, 13, 9, OLED_ON);
    int32_t a1 = s.ang[J_SHOULDER] / 100;                  /* 0 = forward  */
    int32_t a2 = a1 + s.ang[J_ELBOW] / 100 - 90;           /* 90 = straight */
    int ex, ey, wx, wy, jx, jy;
    link_end(SH_X, SH_Y, L1, a1, &ex, &ey);
    link_end(ex, ey, L2, a2, &wx, &wy);
    oled_line(SH_X, SH_Y, ex, ey, OLED_ON);
    oled_line(SH_X + 1, SH_Y, ex + 1, ey, OLED_ON);        /* 2 px thick  */
    oled_line(ex, ey, wx, wy, OLED_ON);
    oled_circle(SH_X, SH_Y, 2, OLED_ON);
    oled_circle(ex, ey, 2, OLED_ON);
    int32_t spread = (9000 - s.ang[J_GRIP]) / 200;         /* 40 open .. 0 closed */
    link_end(wx, wy, 6, a2 + spread + 5, &jx, &jy);
    oled_line(wx, wy, jx, jy, OLED_ON);
    link_end(wx, wy, 6, a2 - spread - 5, &jx, &jy);
    oled_line(wx, wy, jx, jy, OLED_ON);

    /* base, from above: a half dial, 0 deg right .. 180 deg left */
    oled_hline(DIAL_X - DIAL_R, DIAL_Y, 2 * DIAL_R + 1, OLED_ON);
    for (int32_t d = 0; d <= 180; d += 15) {
        int px, py;
        link_end(DIAL_X, DIAL_Y, DIAL_R, d, &px, &py);
        oled_pixel(px, py, OLED_ON);
    }
    link_end(DIAL_X, DIAL_Y, DIAL_R - 1, s.ang[J_BASE] / 100, &jx, &jy);
    oled_line(DIAL_X, DIAL_Y, jx, jy, OLED_ON);

    /* numbers: whole degrees, right column; the jogged pair marked with '>' */
    static const char names[J_COUNT] = { 'B', 'S', 'E', 'G' };
    for (int j = 0; j < J_COUNT; j++) {
        int active = (s.run == RUN_JOG) &&
                     ((s.mode == MODE_JOG_A && (j == J_BASE || j == J_SHOULDER)) ||
                      (s.mode == MODE_JOG_B && (j == J_ELBOW || j == J_GRIP)));
        oled_printf(86, 12 + j * 10, "%c%c%3ld", active ? '>' : ' ', names[j],
                    (long)((s.ang[j] + 50) / 100));
    }
    if (s.run == RUN_PLAY) {
        oled_printf(86, 54, "->%lu", (unsigned long)(s.wp_index + 1u));
    } else {
        oled_printf(86, 54, "v%3lu", (unsigned long)(s.speed / 100u));
    }
}

int app_telemetry(char *body, size_t n)
{
    /* ROBO,<ms>,<base>,<shoulder>,<elbow>,<grip> (deci-degrees),<mode>,<run>,<wp>,<idx>,<speed deg/s> */
    return snprintf(body, n, "ROBO,%lu,%ld,%ld,%ld,%ld,%u,%u,%lu,%lu,%lu",
                    (unsigned long)s.time_ms,
                    (long)(s.ang[J_BASE] / 10), (long)(s.ang[J_SHOULDER] / 10),
                    (long)(s.ang[J_ELBOW] / 10), (long)(s.ang[J_GRIP] / 10),
                    (unsigned)s.mode, (unsigned)s.run,
                    (unsigned long)s.wp_count, (unsigned long)s.wp_index,
                    (unsigned long)(s.speed / 100u));
}
