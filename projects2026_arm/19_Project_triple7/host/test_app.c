/*
 * host/test_app.c - host tests for ARM4 (team Triple 7)
 *
 * Compiles the SAME app.c and health.c the board runs, plus _lib/oled.c's
 * drawing code, with the PC's gcc.  Scripted controls and a fake clock: an
 * hour of arm time runs in well under a second, every time.
 *
 * Build and run:  run.bat  (Windows)   or   ./run.sh  (Git Bash, Linux, macOS)
 * Exit status 0 = every check passed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "health.h"
#include "oled.h"
#include "i2c.h"

/* ---- the fake platform -------------------------------------------------- */
static uint32_t sounds;
void app_sound(uint32_t hz, uint32_t ms) { (void)hz; (void)ms; sounds++; }

static uint32_t i2c_bytes;
int i2c_write_read(uint8_t addr, const uint8_t *w, size_t wn, uint8_t *r, size_t rn)
{
    (void)addr; (void)w; (void)r; (void)rn;
    i2c_bytes += (uint32_t)wn;
    return I2C_OK;
}

/* ---- CHECK -------------------------------------------------------------- */
static int failures, checks;
#define CHECK(cond, ...) do {                                         \
        int ok_ = (cond);                                             \
        checks++;                                                     \
        printf("  %s  ", ok_ ? "PASS" : "FAIL");                      \
        printf(__VA_ARGS__);                                          \
        printf("\n");                                                 \
        if (!ok_) { failures++; }                                     \
    } while (0)

/* ---- scripted inputs ---------------------------------------------------- */
static pad_t pad_idle(void)
{
    pad_t p;
    memset(&p, 0, sizeof p);
    p.knob = 500;
    p.adc_ok = 1;
    return p;
}

static uint32_t rng = 12345u;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static pad_t pad_random(void)
{
    pad_t p = pad_idle();
    p.x = (int16_t)((int32_t)(rnd() % 201u) - 100);
    p.y = (int16_t)((int32_t)(rnd() % 201u) - 100);
    p.knob = (int16_t)(rnd() % 1001u);
    if (rnd() % 40u == 0u)  { p.pressed |= PAD_A; }
    if (rnd() % 10u == 0u)  { p.down    |= PAD_A; }
    if (rnd() % 300u == 0u) { p.pressed |= PAD_B; }
    if (rnd() % 100u == 0u) { p.pressed |= PAD_SEL; }
    return p;
}

static void step(const pad_t *p) { app_step(APP_PERIOD_MS, p); }

static void press(uint8_t bit)
{
    pad_t p = pad_idle();
    p.pressed = bit;
    p.down = bit;
    step(&p);
    p = pad_idle();
    step(&p);                                     /* and release            */
}

static int in_limits(const app_state_t *s)
{
    for (int j = 0; j < J_COUNT; j++) {
        if (s->ang[j] < app_jmin[j] || s->ang[j] > app_jmax[j]) { return 0; }
        if (s->pulse_us[j] < SERVO_MIN_US || s->pulse_us[j] > SERVO_MAX_US) { return 0; }
    }
    return 1;
}

/* ============================================================================
 *  The tests
 * ============================================================================ */
static void test_pulse_map(void)
{
    printf("\n[1] angle -> servo pulse: end points, centre, monotonic, clamped\n");
    uint16_t lo = app_angle_to_us(0), mid = app_angle_to_us(9000), hi = app_angle_to_us(18000);
    CHECK(lo == SERVO_MIN_US && hi == SERVO_MAX_US, "0 deg = %u us, 180 deg = %u us (expected %u, %u)",
          lo, hi, SERVO_MIN_US, SERVO_MAX_US);
    CHECK(mid == (SERVO_MIN_US + SERVO_MAX_US) / 2u, "90 deg = %u us", mid);
    int mono = 1;
    for (int32_t a = 1; a <= 18000; a++) { if (app_angle_to_us(a) < app_angle_to_us(a - 1)) { mono = 0; } }
    CHECK(mono && app_angle_to_us(-500) == lo && app_angle_to_us(25000) == hi,
          "monotonic over 0..180.00 deg, out-of-range angles clamped");
}

static void test_speed(void)
{
    printf("\n[2] knob sets joint speed: full stick, base 0 -> 180 deg sweep time\n");
    uint32_t t_ms[2];
    int16_t knobs[2] = { 0, 1000 };
    for (int k = 0; k < 2; k++) {
        app_init(1);
        pad_t p = pad_idle(); p.knob = knobs[k];
        p.x = 100;                                 /* right: base -> 0       */
        for (int i = 0; i < 1000 && app_state()->ang[J_BASE] > 0; i++) { step(&p); }
        p.x = -100;                                /* left:  base -> 180     */
        uint32_t n = 0;
        while (app_state()->ang[J_BASE] < 18000 && n < 10000u) { step(&p); n++; }
        t_ms[k] = n * APP_PERIOD_MS;
    }
    CHECK(t_ms[0] >= 5800u && t_ms[0] <= 6200u, "knob 0:    180 deg in %lu ms (spec 30 deg/s = 6000 ms)",
          (unsigned long)t_ms[0]);
    CHECK(t_ms[1] >= 960u && t_ms[1] <= 1040u, "knob 1000: 180 deg in %lu ms (spec 180 deg/s = 1000 ms)",
          (unsigned long)t_ms[1]);
}

static void test_latency(void)
{
    printf("\n[3] stick -> servo pulse: does the very next app step change it?\n");
    app_init(1);
    pad_t p = pad_idle();
    step(&p);
    uint16_t before = app_state()->pulse_us[J_SHOULDER];
    p.y = 10;                                      /* a gentle 10 % push     */
    step(&p);
    CHECK(app_state()->pulse_us[J_SHOULDER] != before,
          "shoulder pulse %u -> %u us after ONE step (%u ms) at 10 %% stick",
          before, app_state()->pulse_us[J_SHOULDER], APP_PERIOD_MS);
    app_init(1);
    p = pad_idle(); p.knob = 0; p.y = 1;           /* slowest possible jog   */
    int32_t a0 = app_state()->ang[J_SHOULDER];
    for (int i = 0; i < 50; i++) { step(&p); }
    CHECK(app_state()->ang[J_SHOULDER] > a0, "1 %% stick, knob 0: moved %ld cdeg in 1 s (no truncation to 0)",
          (long)(app_state()->ang[J_SHOULDER] - a0));
}

static void test_limits(void)
{
    printf("\n[4] joint limits: push every joint both ways for 10 s\n");
    int ok = 1;
    uint32_t hits0;
    for (int mode = 0; mode < 2; mode++) {
        for (int dir = -1; dir <= 1; dir += 2) {
            app_init(1);
            if (mode) { press(PAD_SEL); }
            pad_t p = pad_idle(); p.knob = 1000;
            p.x = (int16_t)(100 * dir); p.y = (int16_t)(100 * dir);
            hits0 = app_state()->limit_hits;
            for (int i = 0; i < 500; i++) { step(&p); if (!in_limits(app_state())) { ok = 0; } }
            uint32_t h = app_state()->limit_hits - hits0;
            int at_limit = mode == 0
                ? (app_state()->ang[J_SHOULDER] == (dir > 0 ? app_jmax : app_jmin)[J_SHOULDER])
                : (app_state()->ang[J_ELBOW]    == (dir > 0 ? app_jmax : app_jmin)[J_ELBOW]);
            if (!at_limit || h < 1u || h > 2u) { ok = 0; }
        }
    }
    CHECK(ok, "4 directions x 2 modes: every joint stops AT its limit, never past; 1-2 clicks, not 500");
}

static void record_pose(int32_t b, int32_t s, int32_t e, int32_t g)
{
    /* jog there the honest way would take a bot; set by driving HOME-like:
     * nudge with the stick until each joint is within one step */
    const int32_t target[J_COUNT] = { b, s, e, g };
    pad_t p = pad_idle(); p.knob = 1000;
    for (int pass = 0; pass < 2; pass++) {
        if ((app_state()->mode == MODE_JOG_A) != (pass == 0)) { press(PAD_SEL); }
        for (int i = 0; i < 2000; i++) {
            const app_state_t *st = app_state();
            int ja = pass == 0 ? J_BASE : J_GRIP, jb = pass == 0 ? J_SHOULDER : J_ELBOW;
            int32_t ea = target[ja] - st->ang[ja], eb = target[jb] - st->ang[jb];
            if (ea == 0 && eb == 0) { break; }
            int32_t xa = ea / 4, yb = eb / 4;      /* P controller, 1/4 gain */
            if (xa == 0 && ea) { xa = ea > 0 ? 1 : -1; }
            if (yb == 0 && eb) { yb = eb > 0 ? 1 : -1; }
            xa = xa > 100 ? 100 : xa < -100 ? -100 : xa;
            yb = yb > 100 ? 100 : yb < -100 ? -100 : yb;
            p.x = (int16_t)(pass == 0 ? -xa : xa); /* base: stick right = -  */
            p.y = (int16_t)yb;
            step(&p);
        }
        p.x = p.y = 0;
    }
    press(PAD_A);
}

static void test_replay(void)
{
    printf("\n[5] teach and replay: record 3 poses, play them back in a loop\n");
    app_init(1);
    record_pose(3000, 12000, 6000, 8000);
    record_pose(15000, 4000, 13000, 2000);
    record_pose(9000, 9000, 9000, 5000);
    const app_state_t *s = app_state();
    CHECK(s->wp_count == 3u, "%lu waypoints recorded", (unsigned long)s->wp_count);

    press(PAD_B);
    CHECK(s->run == RUN_PLAY, "B starts replay (run = %u)", s->run);
    uint32_t reached = 0, exact = 1, sync = 1, t = 0, lap_ms = 0;
    uint32_t last_idx = 99;
    pad_t p = pad_idle(); p.knob = 500;
    while (s->laps < 2u && t < 60000u) {
        int32_t before[J_COUNT];
        memcpy(before, s->ang, sizeof before);
        step(&p); t += APP_PERIOD_MS;
        if (s->dwell_ms == APP_DWELL_MS && s->wp_index != last_idx) {
            reached++; last_idx = s->wp_index;
            for (int j = 0; j < J_COUNT; j++) { if (s->ang[j] != s->wp[s->wp_index][j]) { exact = 0; } }
        }
        /* synchronized motion: while a move is under way, no joint that has
         * somewhere to go may have arrived early */
        if (s->seg_active) {
            for (int j = 0; j < J_COUNT; j++) {
                const int32_t *tg = s->wp[s->wp_index];
                if (tg[j] != s->seg_from[j] && s->ang[j] == tg[j]) { sync = 0; }
            }
        }
        (void)before;
        if (s->laps == 1u && lap_ms == 0) { lap_ms = t; }
    }
    CHECK(s->laps >= 2u && reached >= 6u, "2 laps in %lu ms, %lu waypoint arrivals", (unsigned long)t,
          (unsigned long)reached);
    CHECK(exact, "every arrival lands EXACTLY on the recorded angles (0 cdeg error)");
    CHECK(sync, "all joints move together (straight line in joint space)");
    printf("        one lap at 105 deg/s with 3 x %u ms dwell: %lu ms\n", APP_DWELL_MS, (unsigned long)lap_ms);

    p.y = 80;                                      /* operator grabs the stick */
    step(&p);
    CHECK(s->run == RUN_JOG, "stick during replay: stopped within 1 step (%u ms)", APP_PERIOD_MS);

    p = pad_idle(); p.down = PAD_A;
    for (uint32_t ms = 0; ms < APP_CLEAR_MS + 100u; ms += APP_PERIOD_MS) { step(&p); }
    CHECK(s->wp_count == 0u, "holding A for %u ms clears the waypoints (%lu left)", APP_CLEAR_MS,
          (unsigned long)s->wp_count);
}

static void test_home(void)
{
    printf("\n[6] B with nothing recorded: smooth return to HOME\n");
    app_init(1);
    pad_t p = pad_idle(); p.knob = 1000; p.x = 100; p.y = 100;
    for (int i = 0; i < 100; i++) { step(&p); }
    press(PAD_B);
    p = pad_idle(); p.knob = 1000;
    uint32_t n = 0;
    while (app_state()->run == RUN_HOME && n < 1000u) { step(&p); n++; }
    int home = 1;
    for (int j = 0; j < J_COUNT; j++) { if (app_state()->ang[j] != app_home[j]) { home = 0; } }
    CHECK(home && app_state()->run == RUN_JOG, "home reached in %lu ms, then back to JOG",
          (unsigned long)(n * APP_PERIOD_MS));
}

static void test_fuzz(void)
{
    printf("\n[7] fuzz: one hour of random stick, knob and buttons\n");
    app_init(7);
    const uint32_t n = 3600u * 1000u / APP_PERIOD_MS;      /* 180 000 steps */
    uint32_t bad = 0, plays = 0;
    rng = 777u;
    for (uint32_t i = 0; i < n; i++) {
        pad_t p = pad_random();
        step(&p);
        const app_state_t *s = app_state();
        if (!in_limits(s) || s->wp_count > APP_WP_MAX || s->run > RUN_HOME ||
            s->mode > MODE_JOG_B || (s->wp_count && s->wp_index >= s->wp_count)) { bad++; }
        if (s->run == RUN_PLAY) { plays++; }
    }
    CHECK(bad == 0u, "%lu steps (%lu s), illegal states: %lu (limits, pulses, waypoint index)",
          (unsigned long)n, (unsigned long)(n * APP_PERIOD_MS / 1000u), (unsigned long)bad);
    printf("        %lu steps were spent replaying, %lu limit clicks\n", (unsigned long)plays,
           (unsigned long)app_state()->limit_hits);
}

static void test_determinism(void)
{
    printf("\n[8] determinism: same inputs = same arm?\n");
    char a[80], b[80];
    for (int run = 0; run < 2; run++) {
        app_init(99);
        rng = 2024u;
        for (int i = 0; i < 20000; i++) { pad_t p = pad_random(); step(&p); }
        app_telemetry(run ? b : a, sizeof a);
    }
    CHECK(strcmp(a, b) == 0, "run 1 \"%s\" = run 2", a);
}

static void test_draw(void)
{
    printf("\n[9] drawing: does a frame show the arm, and what does it cost on I2C?\n");
    app_init(3);
    oled_clear();
    app_draw();
    int lit = 0;
    for (int y = 0; y < OLED_H; y++) { for (int x = 0; x < OLED_W; x++) { lit += oled_get(x, y); } }
    /* home pose: shoulder 90 deg = upper arm straight up from (26,50) */
    CHECK(oled_get(26, 40) == 1 && oled_get(26, 31) == 1, "upper arm drawn vertical at home; %d pixels lit", lit);
    i2c_bytes = 0;
    oled_flush();
    uint32_t first = i2c_bytes;
    i2c_bytes = 0;
    oled_clear(); app_draw(); oled_flush();
    CHECK(first <= 8u * 129u + 64u, "first frame %lu bytes = %lu us at 400 kHz; a still frame %lu bytes",
          (unsigned long)first, (unsigned long)(first * 45u / 2u), (unsigned long)i2c_bytes);
}

static void test_telemetry(void)
{
    printf("\n[10] telemetry: longest ROBO frame vs the 80-byte buffer\n");
    char body[80], longest_s[80] = "";
    app_init(5);
    int longest = 0;
    rng = 99u;
    for (int i = 0; i < 50000; i++) {
        pad_t p = pad_random();
        step(&p);
        int n = app_telemetry(body, sizeof body);
        if (n > longest) { longest = n; strcpy(longest_s, body); }
    }
    CHECK(longest < (int)sizeof body, "longest body %d bytes: \"%s\"", longest, longest_s);
}

static void test_health(void)
{
    printf("\n[11] health: watchdog logic feeds, starves and forces on time\n");
    health_t h;
    health_init(&h, 4, 1500, 0);
    uint32_t now = 0;
    int v = -1;
    for (now = 10; now <= 1000; now += 10) {
        health_beat(&h, 0);
        if (now % 20 == 0)  { health_beat(&h, 1); }
        if (now % 50 == 0)  { health_beat(&h, 2); }
        if (now % 100 == 0) { health_beat(&h, 3); }
        if (now % 250 == 0) { v = health_check(&h, now); }
    }
    CHECK(v == HEALTH_FEED && h.feeds == 4u, "all beating: verdict %d, %lu feeds in 1 s", v, (unsigned long)h.feeds);
    uint32_t first_starve = 0, force_at = 0;
    for (; now <= 4000 && !force_at; now += 10) {
        health_beat(&h, 0);
        if (now % 20 == 0)  { health_beat(&h, 1); }
        if (now % 100 == 0) { health_beat(&h, 3); }
        if (now % 250 == 0) {
            v = health_check(&h, now);
            if (v == HEALTH_STARVE && !first_starve) { first_starve = now; }
            if (v == HEALTH_FORCE) { force_at = now; }
        }
    }
    CHECK(h.missing == (1u << 2), "missing bitmap 0x%02lX (display)", (unsigned long)h.missing);
    CHECK(first_starve == 1250u, "first starved check at %lu ms (hang at 1000 ms)", (unsigned long)first_starve);
    CHECK(force_at == 2500u, "software reset forced at %lu ms = %lu ms after the last feed",
          (unsigned long)force_at, (unsigned long)(force_at - 1000u));
}

int main(void)
{
    printf("host tests for app \"%s\" (team Triple 7) and the health monitor\n", APP_NAME);
    test_pulse_map();
    test_speed();
    test_latency();
    test_limits();
    test_replay();
    test_home();
    test_fuzz();
    test_determinism();
    test_draw();
    test_telemetry();
    test_health();
    printf("\n%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
