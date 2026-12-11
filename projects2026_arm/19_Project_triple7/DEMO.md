# ARM4 Demo Day Script and Oral Prep (Team Triple 7)

## Tonight: get it running once (about 15 min)

1. Open the folder `projects2026_arm\19_Project_triple7` and run `simulate.bat`.
   It rebuilds, opens Wokwi and opens `diagram.json` in Notepad.
2. In Wokwi, open the **diagram.json** tab, select all, and paste in the Notepad text.
   You should see four servos to the right of the board, top to bottom:
   **base PA8, shoulder PA9, elbow PA10, gripper PA11**.
3. Click into the code editor, press **F1**, choose **Upload Firmware and Start Simulation**,
   and pick `Main.elf`.
4. Check: the banner prints `servos : TIM1 CH1-4 ...`, and the OLED shows the arm upright.
5. Run `host\run.bat`. It must end with **25 checks, 0 failed**. Save the output for the report.
6. Play with the arm for 60 s, then type `stats` in the serial monitor. Save the
   output and fill every **TODO (board)** in `REPORT.md` (idle ‰ from `$SYS`, stack
   %, response times). Take a screenshot for report section 1.

**If the servos don't move but the OLED works:** type `arm`. If the pulses change
there, the firmware is fine, and the problem is the wiring in diagram.json
(the PWM pin of each servo).

## Controls

| Input | Mode A (default) | Mode B |
|---|---|---|
| stick X | base turn | gripper open/close |
| stick Y | shoulder up/down | elbow up/down |
| **SEL** (click the stick) | switch A ↔ B | |
| knob | speed 30 to 180 deg/s | |
| **A** | record the pose (max 8); hold 1 s = clear all | |
| **B** | replay loop / stop; with nothing recorded = go HOME | |

Serial commands: `arm`, `stats`, `health`, `hang display`, `spin app`, `reset`.

## The 10 minutes

| Time | Who | What |
|---|---|---|
| 0:00–0:30 | Fayzulloh | **Pitch:** "ARM4 is a 4-joint robot arm on a Cortex-M0+: you jog it with a joystick, teach it poses, and it replays them. It never passes a joint limit and always obeys the operator." |
| 0:30–3:30 | Azamat drives, Fayzulloh narrates | **Live demo** from a fresh `simulate.bat`: jog the base and shoulder, SEL, then elbow and gripper; knob slow to fast; push into a limit (click, stops); record 3 poses with A; **B** replays; grab the stick, which stops it at once; hold A to clear; B goes HOME. |
| 3:30–4:30 | Fayzulloh | **Numbers slide:** R1–R13 table (limit / measured / pass). Show `arm` and `stats` live. |
| 4:30–6:00 | Azamat | **Fault demo:** type `hang display`. The OLED freezes, health names `display`, there is no IWDG in Wokwi, so the software fallback resets after 1.5 s, the banner shows the reset, and the arm is back at HOME. |
| 6:00–10:00 | both | **Oral:** each member explains their own code. |

## Who owns what (be ready to explain every line)

- **Kaipov Azamat:** `servo.c` (TIM1 PWM, AF2, PSC/ARR, BDTR.MOE, preload), `Main.c`
  changes (servo_write in the APP task, one writer), `diagram.json`, watchdog/fault demo.
- **Karimov Fayzulloh:** `app.c` (jog, limits, teach/replay, straight-line motion,
  drawing), `host/test_app.c`, the `arm` shell command.

## Likely oral questions, with short answers

1. **Why TIM1 and not TIM3?** TIM3 is the buzzer (beep.c changes its frequency) and TIM14
   is the profiler. TIM1 is the only free timer with 4 channels.
2. **PSC and ARR?** PSC = 48 MHz / 1 MHz − 1 = 47, so 1 count = 1 µs. ARR = 19 999,
   so a 20 ms (50 Hz) frame. CCRx = pulse width in µs.
3. **What is MOE?** Main Output Enable, in BDTR. TIM1 is an *advanced* timer, so its outputs
   stay off until MOE = 1, even with CCxE set.
4. **Why preload (OCxPE)?** A new CCR value takes effect at the next update event, so a
   pulse is never cut in the middle (no glitch pulse to the servo).
5. **Why AF2?** Datasheet Table 13: on PA8–PA11, AF2 = TIM1_CH1..CH4.
6. **Angle to pulse?** `544 + cdeg × (2400 − 544) / 18000`; 90° = 1472 µs.
7. **Why centidegrees?** No FPU. In whole degrees a slow jog truncates to 0. We also carry
   the remainder between steps (the host test caught that bug).
8. **How do all joints arrive together?** Interpolate from the segment start:
   `from + (target − from)·pos/len`, where the longest joint sets `len`. Stepping from
   the current angle stalled small joints from rounding (another bug the tests found).
9. **Who writes TIM1? Is there a race?** Only the APP task writes it, right after `app_step()`, inside app_lock.
   One writer, so no lock is needed for TIM1 itself.
10. **Why is health the lowest priority?** If any task hogs the CPU, health starves, feeding
    stops, and the system resets. A watchdog fed from a high-priority task would hide that.
11. **What happens to the arm on reset?** `servo_init()` runs with the HOME pulses before the first
    frame, so the arm goes to a known safe pose. Recorded waypoints are lost (RAM).
12. **Why stop replay when the stick moves?** Operator safety: the arm never fights the person.
    Measured: stopped within 1 step (20 ms).
13. **Why do button presses never get lost?** Input runs twice per app step, so edges are ORed
    ("sticky") until the app takes them.
14. **Why does the console show `missing: display` and then `all tasks beating again`?**
    In Wokwi the I2C bus is slow (~100 kHz), so while the arm moves a display pass takes
    ~100 ms, and the overrun guard then sleeps as long again. Sometimes the display beats less
    than once per 250 ms health window. We measured 3 171 feeds in 1 128 s (2.8/s instead of 4/s),
    but never 1.5 s without a feed, so there is no false reset. A real `hang display` stops the
    beats for good, and the reset follows. On silicon a pass is ~25 ms.
15. **What did measuring find?** `stats` showed the display stack at 174/224 words (77.7 %),
    over the 75 % rule, so we raised it to 256 words (68 %).

## Before presenting

- Re-run `simulate.bat` (it rebuilds with the bigger display stack), use the arm for 60 s,
  type `stats`, and check that the display stack is now about 174/256.
- Practise `hang display` once and watch for the reset banner.
