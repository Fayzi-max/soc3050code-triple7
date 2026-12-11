# ARM4: Joystick-Controlled Robot Arm (Final Report)

**SOC3050 Embedded Software & Design, Lesson 19 Final Project**

**Team Triple 7:** Kaipov Azamat (U2310129), Karimov Fayzulloh (U2310134)

**Track:** D (own idea), running on the Nucleo-C031C6 app board in Wokwi

**Folder:** `projects2026_arm/19_Project_triple7`

**Repository:** <https://github.com/Fayzi-max/soc3050code-triple7> (private; branch `triple7-final`, tag `final`)

Measurements come from three places:
- **Wokwi run of 2026-12-10:** 1 128 s of use, with the `stats`, `arm` and `$SYS` output in §11.
- **Host tests:** `host\run.bat`, 25 checks, 0 failed.
- **The build:** flash and RAM figures.

---

## 1. Summary

ARM4 drives a 4-joint robot arm (base, shoulder, elbow, gripper) with the
app board's joystick. Four hobby servos are fed by **TIM1's four PWM channels**
(PA8–PA11, 50 Hz, 544–2400 µs). The knob sets joint speed from 30 to 180 deg/s.
The OLED (mirrored in the PC station) shows a live side view of the arm, a
top-view base dial and the joint angles. Like an industrial teach pendant,
**A records a pose and B replays the recorded poses in a loop**. All joints move
on a straight line in joint space and arrive together. Touching the stick
during replay stops the arm within one 20 ms step.

Headline numbers:
- **In Wokwi:** 1 128 s run, **100 replay laps** of 3 waypoints, **53.4 % CPU idle**, **0 I2C errors**.
- **Host tests:** **0 limit violations in 1 h of random input**, **0 cdeg replay error**, 180° sweep in exactly **6000 ms / 1000 ms** at knob 0 / 1000.
- **Build:** **zero warnings**, **FLASH 21 744 B / 32 768 B**, **RAM 11 152 B / 12 288 B** (1 136 B free).

![ARM4 in the PC station, driven from Wokwi](station.png)

*Figure 1. The PC station connected to the Wokwi board, 1 206 s into the run.*
- **Left:** side view of the arm (shoulder 63°, elbow 154°, gripper 32°), with the 3 recorded waypoints as dotted outlines.
- **Middle:** the base dial (41°), speed 103 deg/s, 3/8 waypoints, idle 56 %, and joint angles over time.
- **Right:** the board's own OLED, mirrored (`JOG B:GR/EL WP3/8`), and the serial console.

## 2. Requirements and results

| # | Requirement | Limit | Measured | Method | Pass |
|---|---|---|---|---|---|
| R1 | Stick change → new servo pulse | next app step (20 ms) | host: **1st step**. Wokwi: app response avg **1.09 ms**, max **24.4 ms**; 741 of 57 286 steps (**1.3 %**) late | host test [3] + `stats` | ✅ host · ⚠ board, see §4 |
| R2 | Slowest jog never truncates to zero | > 0 movement at 1 % stick, knob 0 | 30 cdeg in 1 s (0.3 deg/s, exact) | host test [3] | ✅ |
| R3 | Joint speed set by knob | 30 / 180 deg/s ±3 % | 180° in **6000 ms** / **1000 ms** (0 % error) | host test [2] | ✅ |
| R4 | Joints never pass their limits; pulses stay 544–2400 µs | 0 violations in 1 h | **0** in 180 000 steps; Wokwi pulses seen 874–2131 µs | host fuzz [7] + `arm` | ✅ |
| R5 | Limit click once per arrival, not every step | 1–2 clicks per 10 s push | 1–2 (host); 10 limit hits over the whole Wokwi run | host test [4] + `arm` | ✅ |
| R6 | Replay accuracy | 0 cdeg error at every waypoint | **0 cdeg**; **100 laps** completed in Wokwi | host test [5] + `arm` | ✅ |
| R7 | Synchronized motion | no joint arrives before the others | 0 early arrivals | host test [5] | ✅ |
| R8 | Operator override during replay | stops within 1 step (20 ms) | 1 step | host test [5] | ✅ |
| R9 | Hang → reset | software reset ≤ 2.5 s after hang | forced **1500 ms** after the last feed | host test [11] + live `hang display` | ✅ host · shown live at the demo |
| R10 | CPU idle after ≥ 60 s of use | ≥ 30 % | **53.4 %** (`$SYS` 534 ‰; `stats` 54.5 %) | `$SYS`, `stats` | ✅ |
| R11 | Every task stack | ≤ 75 % used after 60 s | worst was **display 174/224 = 77.7 %**, a **fail**. Fixed: stack raised to 256 words, so the same use is **68.0 %**. Every other task ≤ 61.8 % | `stats` | ✅ after fix (re-check `stats`) |
| R12 | RAM headroom | ≥ 1 KB | **1 136 B** (after the stack fix) | build (`RAM: 11152 B`) | ✅ |
| R13 | Telemetry frame fits its buffer | < 80 B | longest **42 B** | host test [10] | ✅ |

## 3. Architecture

```
          +---------+   pad_t (sticky edges)   +----------+  pulse_us[4]  +--------+
 stick -->|  input  |------------------------->|   app    |-------------->|  TIM1  |--> 4 servos
 knob  -->| 100 Hz  |                          |  50 Hz   |  servo_write  | CH1..4 |    PA8..PA11
 A/B/SEL->| prio 5  |<--- sound mailbox -------| prio 4   |               +--------+
          +---------+   (input owns TIM3)      +----------+
               |                                   | app_lock (mutex)
            buzzer                    +------------+-------------+
                                      |                          |
                                +-----------+              +-----------+
                                |  display  |  bus_lock    |   telem   |---> $ROBO, $SYS
                                |  20 Hz p2 |---> I2C OLED |  10 Hz p3 |     (USART2)
                                +-----------+              +-----------+
          health 4 Hz prio 1 (lowest): feeds the IWDG only if input, app, display, telem all beat
          shell (prio 1): arm, stats, health, scan, hang/spin <task>, reset, quiet/loud
```

**Task table**

| Task | Period | Prio | Does | Beats health |
|---|---|---|---|---|
| input | 10 ms | 5 | buttons, ADC (stick, knob), buzzer | yes |
| app | 20 ms | 4 | `app_step()` + `servo_write()`, **only writer of TIM1** | yes |
| telem | 100 ms | 3 | `$ROBO` 10 Hz, `$SYS` 1 Hz | yes |
| display | 50 ms | 2 | redraws only when the arm state changed; `app_draw()` then `oled_flush()`; overrun guard | yes |
| health | 250 ms | 1 | feeds the watchdog if all four beat | n/a |
| shell | on input | 1 | commands | n/a |

**Shared data**

| Data | Writer → reader(s) | Protection |
|---|---|---|
| controls (`pad_t`) | input → app | 2-line critical section; button edges accumulate (sticky) |
| sound request | app → input | one-slot mailbox, `snd_req` written last |
| arm state (`app_state_t`) | app → display, telem, shell `arm` | `app_lock` mutex; the shell copies it under the lock and prints after releasing it |
| TIM1 CCR1–4 | app only | one writer, no lock needed; preload (OCxPE) applies it at the frame edge |
| I2C1 | display, shell `scan` | `bus_lock` |
| UART | everyone | `print_lock`, whole lines |

**Why these priorities.** Input is highest, so a press is never missed (100 Hz
debouncing). App is next, so the servo update is not delayed by telemetry or
drawing. Display is low because a late frame costs nothing physical. Health
is lowest on purpose: if any task hogs the CPU, health starves, and the
watchdog resets.

## 4. Timing budget

| Task | Estimated cost [E] | Period | CPU [E] | Measured resp avg / max | Measured CPU |
|---|---|---|---|---|---|
| input | 0.15 ms | 10 ms | 1.5 % | 0.23 / 0.52 ms | 0.0 % |
| app (step + 4 CCR stores) | 0.05 ms | 20 ms | 0.3 % | 1.09 / **24.4 ms** | 0.0 % |
| telem | 0.4 ms | 100 ms | 0.4 % | 3.52 / 7.21 ms | 3.6 % |
| display (draw + I2C flush) | 1.5 ms draw + 24.5 ms flush at 400 kHz | 50 ms | 3 % + flush | 23.5 / 34.3 ms | **41.3 %** |
| health | — | 250 ms | — | — | 0.3 % |
| idle | | | | | **54.5 %** |

Measured in Wokwi over a 1 146 s window (input ran 114 572 times).

**Differences of more than 2×, explained:**
- **The display uses 41 % of the CPU, not 3 %.** The I2C driver is polled, so time on
  the bus is CPU time, and Wokwi's I2C runs at about 100 kHz instead of 400 kHz.
  `$SYS` shows 3 274 149 OLED bytes in 1 128 s, which is 2.9 kB/s or about
  **2.7 full frames per second while the arm moves**. The display task redraws only
  when the arm state changes, so a still arm costs almost nothing.
- **App max response is 24.4 ms (estimate 0.05 ms) and telem avg is 3.5 ms (estimate 0.4 ms).**
  Response time includes waiting. The app waits on `app_lock` while the display holds it
  to draw, and in Wokwi drawing is slow. That is a bounded priority inversion: 741 of
  57 286 app steps (1.3 %) were late, at most by 4.4 ms. The Wokwi CPU is also slower
  than silicon, which explains telem's `snprintf` cost.
- The total stays well under the 70 % budget: idle is 54.5 %.

## 5. Memory budget

| | Used | Of | Note |
|---|---|---|---|
| FLASH | 21 744 B | 32 768 B | 66.4 %. Template steer was 18 800 B; adds servo.c, a 182 B sine table, the `arm` command, the redraw-on-change check and the display overrun guard |
| RAM | 11 152 B | 12 288 B | 90.8 %, **1 136 B free** (≥ 1 KB required) |
| `app_state_t` | ≈ 230 B | | 8 waypoints × 4 joints × 4 B = 128 B |

**Stack high-water marks** (Wokwi `stats` after 1 146 s, words used / size):

| Task | Used / size | Use | |
|---|---|---|---|
| input | 32 / 160 | 20.0 % | |
| app | 40 / 256 | 15.6 % | |
| telem | 178 / 288 | 61.8 % | |
| display | 174 / 224 | **77.7 %** | over 75 %, so the stack was raised to 256 words: 68.0 % |
| health | 130 / 256 | 50.8 % | |
| shell | 164 / 320 | 51.3 % | |
| idle | 16 / 64 | 25.0 % | |

## 6. Testing

`host\run.bat` compiles the **same `app.c` and `health.c`** that the board runs,
using the PC's gcc. It runs **25 checks, 0 failed**:

1. pulse mapping: end points, centre, monotonic, clamped
2. speed at knob 0 and knob 1000
3. latency (next step) and the slowest jog
4. limits in 4 directions × 2 modes
5. teach and replay: exact arrival, synchronized motion, override, clear
6. homing
7. **1 h fuzz** (180 000 steps of random stick, knob and buttons)
8. determinism
9. drawing and I2C bytes per frame
10. telemetry length
11. health/watchdog timing

**The tests found three real bugs in the first version:**
- **Fixed-point truncation:** at 1 % stick and knob 0, a step is 0.6 cdeg, and
  integer division made it 0, so the joint never moved. Fix: the remainder is
  carried to the next step (`jog_delta()`).
- **Missed limit click:** a joint landing exactly on its limit (base 90° → 0° in
  steps of 3.6°) gave no click. Fix: click on the transition "not at limit → at limit".
- **Unsynchronized arrival:** stepping each joint `d*step/dmax` from its current
  angle let small joints stall from rounding. Fix: interpolate from the
  segment start (`seg_from + (target − from)·pos/len`), so all joints arrive
  on the same step with zero accumulated error.

**Wokwi observation log** (2026-12-10, driven from the PC station)

| Did | Expected | Saw |
|---|---|---|
| boot | banner, servos line, arm at home | station connected; arm drawn; `$SYS` every second |
| jog in mode A and B, push into limits | joints follow, clamp at limits, click | `arm`: mode B, **10 limit hits**, angles 41.3/63.5/153.9/32.1°, pulses 969/1198/2131/874 µs in TIM1 CCR1–4 |
| record 3 poses with A, then replay with B | loops through the 3 poses | `arm`: 3 waypoints (0/15/158/10, 41/81/106/57, 41/54/160/81°), **100 laps** completed |
| use for ≥ 60 s, `stats` | idle ≥ 30 %, stacks ≤ 75 % | idle 54.5 %; display stack 77.7 % (fixed, §5) |
| watch the health log | quiet unless a task hangs | `missing: display` messages that clear on the next check (§7) |

## 7. Faults

| Fault | How injected | Defined behaviour |
|---|---|---|
| A task hangs | `hang display` (or app/telem/input) | health stops feeding; after 1.5 s the software fallback resets (Wokwi has no IWDG); the banner shows the reset cause; the arm boots to the HOME pose |
| A task spins (CPU hog) | `spin app` | every lower task starves, including health, so the watchdog resets |
| Stick pushed past a joint limit | normal use | joint clamps at the limit, one click, never passes (R4) |
| Operator interferes during replay | move the stick | replay aborts within 20 ms (R8) |
| Waypoint memory full | A a 9th time | low buzz, nothing overwritten |
| ADC fails at boot | (`pad_init()` error) | stick and knob read 0, so the arm stays still; buttons still work |

**Observed in Wokwi: the display sometimes misses a health check.** While the arm
moves, a display pass in Wokwi takes about 100 ms of slow I2C, and the overrun guard
then sleeps as long again. So the display sometimes beats less than once per 250 ms
health window. The log then prints `missing: display`, and the next check prints
`all tasks beating again`.

`$SYS` shows **3 171 feeds in 1 128 s (2.8 per second, against 4 checks per second)**.
The watchdog never went 1.5 s without a feed, so no false reset happened. A real hang
(`hang display`) stops the beats for good, and the reset follows. On silicon a pass
takes about 25 ms, so this would not occur.

## 8. Facts checked

| Fact | Where checked |
|---|---|
| `RCC->APBENR2` bit `TIM1EN` | `stm32c031xx.h` (`RCC_APBENR2_TIM1EN`) |
| `TIM_CCMRx_OCyM` / `OCyPE`, `TIM_CCER_CCyE`, `TIM_EGR_UG`, `TIM_CR1_ARPE` | `stm32c031xx.h` |
| `TIM_BDTR_MOE` required on the advanced timer TIM1 | `stm32c031xx.h` + RM0490 (TIM1 chapter) |
| PA8/PA9/PA10/PA11 = TIM1_CH1..CH4 on **AF2** | STM32C031x4/x6 datasheet DS13867 Rev 4, Table 13 "Port A alternate function mapping", p. 35 |
| Wokwi Nucleo-C031C6 supports TIM1 | docs.wokwi.com board page (template README) |
| Wokwi pin names PA8, PA9, PA10, PA11, 5V.x, GND.x | `_targets/c031c6-pins.json` |
| `wokwi-servo` pins `PWM`, `V+`, `GND`; 0–180° with hard stops; no pulse range documented | docs.wokwi.com/parts/wokwi-servo |
| Servo pulse range 544–2400 µs | Arduino Servo default (Wokwi documents none; lesson 06 Lab Part 4) |

## 9. What was not verified

- **The display stack after the fix:** 256 words were not re-measured. The 68 % figure is the same 174 words over the new size. Run `stats` once more.
- **The board's `hang display` timing** was not captured in the Wokwi log above. It is shown live at the demo. The host test covers the logic.
- **Wokwi's servo pulse range** is undocumented, so the servos may not use their full 0–180° travel.
- **Everything runs on Wokwi, not silicon.** The CPU and I2C timings are the simulator's.
- **No physical arm was built.** Link lengths on the OLED (20 px / 17 px) are illustrative.

## 10. AI use

| Tool | What for | What we changed / checked |
|---|---|---|
| Claude (Anthropic) | drafted `app.c`, `servo.c`, the host tests, the station view and this report from our design | we reviewed every line; the host tests found 3 bugs that were fixed (§6); the Wokwi `stats` run found the display stack over 75 % (fixed, §5); register names checked against `stm32c031xx.h` and the datasheet |

## 11. Appendix

**`$SYS` (1 128 s into the run):** `$SYS,1128003,534,1484899,0,3274149,3171*69`.
The fields are time 1 128 003 ms, idle 534 ‰, 1 484 899 context switches, 0 I2C errors, 3 274 149 OLED bytes and 3 171 watchdog feeds.

**`stats`:**
```
task     pri  cpu%   stack used/size   period  runs  resp avg/max us  late  over
input      5   0.0    32/160   words   10 ms 114572    229/518       0 ms    0
app        4   0.0    40/256   words   20 ms 57286   1094/24378     4 ms  741
telem      3   3.6   178/288   words  100 ms 11457   3519/7208     25 ms    0
display    2  41.3   174/224   words   50 ms  3221  23465/34332     7 ms    0
health     1   0.3   130/256   words
shell      1   0.0   164/320   words
idle       0  54.5    16/64    words
```

**`arm`:**
```
arm: jog, mode B, speed 103 deg/s, 10 limit hits, 100 laps
  joints  base 41.27  shoulder 63.48  elbow 153.92  grip 32.09 deg
  pulses  969 1198 2131 874 us (TIM1 CCR1-4)
  wp1    0 15 158 10 deg
  wp2    41 81 106 57 deg
  wp3    41 54 160 81 deg
```

**Host tests:** `host\run.bat` → `25 checks, 0 failed`. The full output is printed by running it.
