# SOC3050 Final — Overview and Study Guide

**Embedded System and Software Design · Fall 2026 · ARM edition**

This guide tells you what the final covers and what it looks like. It is
short on purpose. The final asks about **big ideas**: what a design does,
why, and what goes wrong without it. If you understand this guide and can
answer the practice problems in section 6 without looking, you are ready.
Each lesson section names the slides to re-read.

**Contents**

1. Exam format
2. Scope, and the ideas that come back in every lesson
3. Study notes, lesson by lesson (12–18)
4. Formula and fact sheet
5. Glossary
6. Practice problems, with answers
7. How to prepare

---

## 1. Exam format

| | |
|---|---|
| Duration | **60 minutes** |
| Questions | **33 multiple-choice questions**, one mark each, total 33 |
| Answers | Four options (A–D) per question. **Choose exactly one.** |
| Answer sheet | Write each answer on the answer sheet on the cover page. **Only the answer sheet is marked.** |
| Pen | Blue or black, non-erasable. No pencil, highlighter or correction pen. |
| Materials | **None.** Closed book, no notes, no calculator, no electronic devices. |
| Identification | Name (capital letters), student ID and section number on every page. **A wrong section number is penalised.** |

There is no penalty for a wrong answer, so answer every question.

The final is **easier than the midterm**. The questions are about ideas,
not register bits. Expect to:

- **say what happens**: "the robot does X; what happens next?";
- **say why**: "why does the design do it this way?";
- **choose the right rule**: which sensor to trust, which layer wins, which
  value decides;
- do **very light arithmetic** at most (for example, the average of two
  wheel speeds).

You will **not** be asked to write code, recall register addresses, or
remember measured numbers such as lap times, byte counts or gains.

---

## 2. Scope, and the ideas that come back in every lesson

Everything in the slide decks of lessons **12 to 18** is in scope. Every
lesson gives 4 or 5 questions.

| Lesson | Deck | Questions |
|---|---|---|
| 12 | Game: An Arcade on a 128×64 Screen | 5 |
| 13 | Drone Attitude: Flying a Quadcopter That Does Not Exist | 5 |
| 14 | Drone Missions: Where to Go, and How to Come Home | 5 |
| 15 | Robot Line Follower: A Robot That Lives Inside the Chip | 5 |
| 16 | Robot Navigation: Find the Way Across a Room You Have Never Seen | 4 |
| 17 | Robot Balancing: PID vs LQR | 5 |
| 18 | Robot Competition: A Sumo Tournament Inside the Chip | 4 |

The decks are online at **https://gnoejh.github.io/soc3050code/**.

### The ideas that come back

Lessons 12–18 build different machines with the **same few ideas**. Learn
these once and you have half of every lesson.

| Idea | In one sentence | Lessons |
|---|---|---|
| **Software-in-the-loop (SITL)** | The control code is real; only the world (physics, sensors) is simulated, on the same chip. | 13–18 |
| **The contract** | The controller sees only a sensor struct and writes only an actuator struct, e.g. `control_step(const sensors_t *in, actuators_t *out)`. It is never told the truth, so the same file works on a real robot. | 12 (`pad_t`), 13–18 |
| **No sensor is perfect** | Fast sensors drift (gyro, accelerometer); slow sensors don't drift but are noisy or late (accelerometer-for-tilt, GPS). Combine them. | 13, 14, 16, 17 |
| **Complementary filter** | Trust the gyro for fast changes and the slow sensor for the long run: `est = α(est + rate·dt) + (1 − α)·slow`. | 13, 14, 17 |
| **Cascade** | Loops inside loops; the inner loop must be several times faster than the outer one, and every stage has a limit. | 13, 14, 17 |
| **PID** | P pushes, I removes a steady offset (wind, a weak motor), D damps (adds "lead"). | 13, 14, 15, 17 |
| **Failsafes first** | Safety checks run before any control law, every cycle, so no mode can skip them. | 13, 14, 17 |
| **Determinism** | Same seed and same inputs give the bit-identical result, so a change you see was caused by your change. | 12, 14, 18 |
| **Physics sets limits** | Some limits no code can beat: tyre grip in a corner, motor lag. | 15, 18 |
| **Memory and time budgets** | 32 KB flash, 12 KB RAM, no FPU: map size and per-call time are budget decisions. | 16, 18 |

---

## 3. Study notes, lesson by lesson

### Lesson 12 — Game: An Arcade on a 128×64 Screen

**What this lesson is about.** We build a small arcade (SNAKE, BREAKOUT,
FLAP). The big idea is **a loop that keeps time**: the game updates at a
fixed tick, whatever else is slow. The games are pure C, so the same code
also runs and is tested on a PC. (How the picture reaches the display is not
on the exam.)

**Key ideas**

1. **Two halves: platform and game** (slide 2). The games never read a clock,
   a pin or a register. They get the input (`pad_t`) once per tick, draw into
   RAM, and ask for sounds with `sfx()`. Only `Main.c` touches the hardware.
   So the same games run unchanged on a PC (the host test). Later lessons use
   the same split: `control_step()` for a drone or robot (slide 30).

2. **Fixed-step game loop** (slide 12). One tick = **20 ms** (50 updates per
   second). Game speed comes from `next += TICK_MS`, not from how long drawing
   takes. **A slow frame does not slow the game: the next frame runs two
   updates.** If nothing is due, the loop sleeps with `__WFI()`.

3. **The spiral of death** (slide 13). If the loop is so far behind that
   catching up takes longer than the time it is catching up on, it would never
   draw again. `MAX_CATCHUP` (4 updates in a row) stops this: the loop drops
   the lost time, so the game **slows down instead of freezing**.

4. **Deterministic** (slides 12, 20). A fixed step plus a seeded random
   generator means **same seed + same inputs = the same game**, every time.
   That is what makes the host test possible.

5. **Superloop, not the RTOS** (slide 15). A game is one pipeline
   (input → update → draw). Splitting it into tasks buys locking and no
   parallelism. **The RTOS earns its place when deadlines differ** (e.g. a
   drone's control loop vs a slow display, lessons 13–17).

6. **Input: levels and edges** (slide 16). `pressed` = went down since the
   last read (true for one call only); `down` = still held. FLAP's flap uses
   `pressed`, so holding the button does not flap 50 times a second. SNAKE
   steers with the stick **level**.

7. **Small game tools** (slides 17–21).
    - **`const` is enough on ARM** (17): `const` tables go to flash
      (`.rodata`); one address space, so no `PROGMEM` as on the AVR.
    - **Physics = Euler integration** (18): `vy += GRAVITY; by += vy;`.
      Integer maths **truncates toward zero**, so keep positions in 1/256 px.
    - **Collision = four comparisons** (19): two boxes overlap or they don't.
      One step must be smaller than the thinnest thing it can hit.
    - **xorshift32 random numbers** (20): shifts and XORs, no divide; the
      same seed gives the same game. Not for secrets.
    - **Sound** (21): TIM3 PWM keeps the tone going with no CPU.

8. **`$SCORE` checksum** (slide 26). A checksum catches **accidents** (a
   mistyped digit, a cut line), not **cheating** (a score faked and
   checksummed by hand).

**Remember:**
- Fixed timestep: game speed is set by the tick, not by how fast frames draw.
- A slow frame makes the next frame run two updates; `MAX_CATCHUP` prevents the spiral of death.
- Same seed + same inputs = the same game (deterministic).
- One pipeline → one superloop; the RTOS is for different deadlines.
- Keep games pure C (no registers), so they can be tested on a PC.

### Lesson 13 — Drone Attitude: Flying a Quadcopter That Does Not Exist

**What this lesson is about.** A quadcopter can only change one thing: the
speed of each of its four motors. This lesson writes the flight controller
(`control.c`) that reads a gyro and an accelerometer, estimates the tilt, and
chooses the four motor speeds 250 times a second. There is no real drone: a
physics model (`world.c`) runs in its own task on the same chip, and the
controller cannot tell the difference.

**1. How a quad flies (slides 0c-0f).**
- A propeller throws air down; the air pushes it up. That push is **thrust**.
  Speed is the only control, it cannot change instantly (motor lag, 30 ms),
  and a motor cannot push down (0 to full).
- **Hover:** the four thrusts add up to the weight. Here each motor needs
  about **31 %** of full thrust. The spare thrust is what lets it steer.
- Two propellers spin clockwise (M0, M2) and two counter-clockwise (M1, M3),
  on the diagonals, so their twists cancel and the frame does not spin.

| Move | Faster | Slower |
|---|---|---|
| throttle up | all four | none |
| roll right | left side (M0, M3) | right side (M1, M2) |
| pitch nose up | front (M0, M1) | rear (M2, M3) |
| yaw right | CCW pair (M1, M3) | CW pair (M0, M2) |

Yaw is the **weak** axis: it uses only the small drag twist (slide 0f).

**2. To move, it tilts (slide 0g).** Thrust always points out of the top.
Tilt it and part of the thrust pushes sideways: **a = g · tan θ**. So
**attitude is how a drone steers.**

**3. Why a computer must fly it (slide 0h).** A quad is not stable: tilt it
and it stays tilted. So it runs a **feedback loop** (sense, estimate,
compare, decide, act) every 4 ms. Stick = "be at 20° of roll" (angle mode).

**4. SITL and the contract (slides 1, 1b, 2).** **Software-In-The-Loop**: the
real flight code flies a simulated aircraft. `control.c` sees only
`sensors_t` in and `actuators_t` out - no registers, no RTOS - so the same
file also runs on a PC (`host/sitl.c`). The pilot's stick is just another
input. `seq` (+1 per IMU sample) makes a frozen sensor visible.

**5. Neither sensor is enough alone (slides 6-8).**

| Sensor | Good | Bad |
|---|---|---|
| accelerometer (tilt from gravity) | **never drifts** | noisy: motor vibration shakes every sample |
| gyro (integrate the rate) | smooth, ignores shaking | a constant **bias integrates into a ramp** (drift without limit) |

Gyro only: it flew "level" by its estimate while truly leaning 26° - *a
failsafe is only as good as the number it checks* (slide 8).

**6. The complementary filter (slides 9-11).** Take the **fast** part of the
gyro and the **slow** part of the accelerometer:
`roll = α·(roll + gyro·dt) + (1 − α)·roll_acc`. Default **α = 0.98**.
- Time constant **τ = α·dt / (1 − α)** (0.98, dt 4 ms → about 0.2 s).
- Leftover bias error = **bias × τ** - a constant, not a ramp.
- α near 1: smoother, but more bias error. α near 0: less bias error, more
  vibration noise. α = 0 is accelerometer only; α = 1 is gyro only.

**7. Two loops and the PID (slides 12-14).** The **outer** loop turns an
angle error into a rate request; the **inner** loop turns a rate error into
differential thrust. The inner loop must be several times faster than the
outer. Rate PID: P = main push, I = trims a weak motor, D = damping (taken
on the **measurement**, so a stick jump does not kick the motors).
**Anti-windup:** stop integrating while the output is pinned at its limit.
Without it, a drone held still and then released flipped over (slide 14).

**8. Mixer, signs and limits (slides 3, 15, 16).** The **mixer** turns roll,
pitch, yaw and throttle into four motor commands. Flip one sign and every
correction pushes the wrong way: positive feedback runs away and it crashes.
Clamps: rate request ±200 °/s, each axis ±0.25, each motor 0..1.

**9. When not to fly (slides 17-18).** Arm only with throttle low, after
0.5 s of good samples, and when level. Disarm past 60° tilt, on an absurd or
NaN reading, or if `seq` freezes. A failsafe must not re-arm itself: cycle
the switch. Every comparison with NaN is false, so the code writes
`!(x < 35)` - this catches NaN; `x > 35` would let it through.

**10. Tuning and the firmware (slides 19-22).** The knob scales Kp. **Too
low** oscillates (the inner loop cannot keep up with the outer); **too high**
buzzes (the lags add up to half a cycle). Five RTOS tasks: world 500 Hz
(highest priority), ctrl 250 Hz, pilot, shell, display. Shared structs are
copied with interrupts off so a copy is never torn. Measured with SysTick:
the **simulated IMU cost more CPU than the flight controller** - measure
before you optimise.

**Remember:**
- A quad steers only by changing four motor speeds; it moves by tilting (a = g·tan θ).
- Gyro drifts, accelerometer is noisy: the complementary filter (α = 0.98) uses both.
- Two loops: outer angle → rate, inner rate → thrust; the inner must be faster.
- Anti-windup, correct mixer signs and failsafes keep it from flipping.
- A failsafe can only check what it can see (the estimate, not the truth).

### Lesson 14 — Drone Missions: Where to Go, and How to Come Home

**What this lesson is about.** Lesson 13 kept a drone level. This lesson makes
it *go somewhere*: hold a position, fly waypoints sent from Python, and come
home by itself when something goes wrong (failsafes). There is no drone in
Wokwi, so the firmware carries a simulated drone in its own RTOS task, and the
flight computer sees it only through noisy, late sensors.

**1. Two tiers: aircraft and ground (slide 1).**

| | On the aircraft (C, RTOS) | On the ground (Python) |
|---|---|---|
| here | `flight.c` in the `ctl` task | `host/mission.py` |
| owns | estimation, control, modes, **failsafes** | the mission, the log, the score |
| rate | 50 Hz, hard deadline | whenever a human clicks |
| if the link dies | keeps flying, decides for itself | can only watch |

Rule: anything that must happen **in time**, or when nobody is listening,
lives on the aircraft. The ground sends *intentions* ("fly these points",
"come home"), never stick movements.

**2. One contract between plant and controller (slide 2).**
`void control_step(const sensors_t *in, actuators_t *out);`
The flight computer sees the world **only** through `sensors_t` (acceleration,
compass, barometer, a GPS fix that is 200 ms old). It commands tilt, thrust and
yaw rate through `actuators_t`.

**3. Time-scale separation (slide 3).** The attitude loop of lesson 13 is
replaced by a simple 80 ms lag. That is fair because the inner loop is much
**faster** than the outer one. Rule of thumb: each loop **5-10x slower** than
the loop inside it. Near 1x, position hold falls apart.

**4. Physics: to move sideways, tilt (slides 4-6).**
- A multirotor pushes only along its own axis, so it must **tilt** to move.
  Tilting costs lift: at 25 degrees the vertical thrust falls by
  `1 - cos 25° = 9%`.
- Drag acts on speed **relative to the air**: `a -= 0.35 (v - wind)`. Hovering
  in an 8 m/s wind needs `0.35 x 8 = 2.8 m/s²` of push.
- Wind = steady part (the knob) + random gusts from **xorshift32**. It is
  **deterministic**: same seed = same storm, bit-identical flight. So if a
  number changes, your change did it (slide 5).
- Battery drain grows with **thrust^1.5**; flying hard costs more (slide 6).
  `BAT_LOW` 25 % -> RTL; `BAT_CRIT` 10 % -> LAND where you are.

**5. Sensors lie a little (slide 7).** Accelerometer: fast but has a bias, so
integrating it **drifts**. GPS: no drift, but only 10 Hz, **200 ms late**, and
it **wanders** slowly (0.65 m RMS). No filter can remove an error that every
GPS fix shares.

**6. Estimation: predict, then correct (slides 8-10).**
- **Alpha-beta filter**: predict with the accelerometer every 20 ms; correct
  with GPS every 100 ms. `alpha` = how much of the surprise goes to position,
  `beta` = how much to velocity. Fixed-gain cousin of the Kalman filter.
- **Delayed-state fusion** (slide 9): a late GPS fix is compared with the
  estimate from **200 ms ago** (kept in a ring buffer `fc.hx[]`), not with now.
  Comparing with now blames the GPS for distance flown meanwhile.
- **Altitude: complementary filter** (slide 10): trust the accelerometer for
  fast changes and the barometer for the average.

**7. Cascaded control (slides 11-13).**
position -> (KP_POS) -> velocity setpoint -> (velocity PI) -> acceleration ->
tilt and thrust -> lesson 13 -> physics.
- Each block has one job and one **limit**. Tilt is limited to 25°, so no
  position error can command more than a 25° lean. Limits make the cascade safe.
- Slide 12 turns "wanted acceleration" into tilt + thrust (slide 4 backwards).
- **The integral term is a wind gauge** (slide 13): with only P, the drone
  settles **downwind** (it needs an error to lean). With the integral (`KI_VEL`)
  it leans into the wind with no offset, and the integral value tells the wind.

**8. Seen, blind, true (slide 14).**

| error | meaning | who fixes it |
|---|---|---|
| seen = estimate - setpoint | what the controller knows | tuning |
| blind = truth - estimate | what the estimator gets wrong | better sensors |
| true = truth - setpoint | what a person on the ground sees | both |

The drone **reports** the seen error but **is judged** on the true one.

**9. Flight modes and failsafes (slides 15-19).**
- One state machine: DISARMED -> TAKEOFF -> HOLD or MISSION -> RTL -> LAND ->
  DISARMED. Every change goes through `enter()`, which logs it and gives a
  defined setpoint. RTL climbs to at least 10 m first, flies home, lands on home.
- **Line following** (slide 16): split the error into along-track and
  cross-track, so the correction back to the line gets its own budget.
- A waypoint is "reached" when the **estimate** is within `ACCEPT` (1 m)
  (slide 17).
- **Failsafes outrank every command** (slide 18), checked every 20 ms
  **before** the mode logic. Critical battery -> LAND in place (checked first);
  low battery or fence break -> RTL.
- **Pre-flight checks** (slide 19): a mission that breaks the fence is refused
  on the ground; arming needs 1 s of GPS and enough battery.

**10. Link, parser, tasks (slides 20-23).**
- MAVLink-lite: printable `$...` frames; positions are **integers in
  decimetres** (no floats on the wire). No handshake: host waits for `$ACK`,
  resends up to 3 times.
- The parser **trusts nothing**: checksum, length (refused, never truncated),
  field count, strict numbers, range. A valid checksum means only *undamaged*,
  not *sensible* (slide 21).
- Scoring uses `$TRU`, the simulator's truth (slide 22).
- Five tasks; `world` has the **highest** priority (physics never stalls).
  One lock order (`fc_lock` then `world_lock`) = no deadlock. "Copy, then work"
  under a lock (slide 23).
- M0+ has **no FPU**: each float operation is a library call (slide 26).

**Remember:**
- To move sideways a drone must tilt; the ground sends intentions, the aircraft decides in time.
- Accelerometer drifts, GPS is late and slow: combine them, and compare a late fix with the past.
- Cascade = loops with limits, each 5-10x slower than the one inside; the integral term cancels steady wind.
- Failsafes are checked first, every cycle: critical battery -> LAND, low battery or fence -> RTL.
- Report the seen error, be judged on the true one; a good checksum is not a sensible frame.

### Lesson 15 — Robot Line Follower: A Robot That Lives Inside the Chip

**What this lesson is about.** A small robot races laps of a taped track, but
there is no real robot: its motors, tyres, seven light sensors and the track
are a **world task** inside the same firmware. Your controller is a separate
task that sees only what a real line follower would see and answers with two
wheel speeds. This split is called **Software-In-The-Loop (SITL)**, and the
later drone and robot lessons are built the same way.

**1. Software-In-The-Loop: world vs controller (slides 2, 3, 28).**

| Task | Priority | Rate | Job |
|---|---|---|---|
| `world` | 5 (highest) | 200 Hz (every 5 ms) | physics: motors, tyres, sensors, encoders; also the judge |
| `control` | 4 | 100 Hz (every 10 ms) | `control_step()`: sensors in, wheel speeds out |

- The controller gets `sensors_t` (7 line readings, 2 encoder counts, the knob, the time) and returns `actuators_t` (left and right wheel speed, mm/s).
- The controller is **never told where the robot is**. It cannot cheat.
- Replace `world.c` with real sensor and motor drivers and **`control.c` does not change**. It also runs unchanged on a PC (`host/sitl.c`).
- Sensor readings: 0..1000. **1000 = black tape, about 100 = white floor.**

**2. Five tasks, rate-monotonic priorities (slide 4).** Shorter period = higher
priority. The world must never be late ("a late physics step is a robot that
teleports"). The display (100 ms, priority 1) gets whatever time is left.

**3. Differential drive: how the robot steers (slide 5).**

```
v     = (wl + wr) / 2          forward speed
omega = (wr - wl) / 100 mm     turn rate (wheels 100 mm apart)
```

- The robot does not turn a wheel to steer. It **speeds one side up and slows the other**.
- Right wheel faster = turn left. Controller output: `left = v - turn`, `right = v + turn` (slide 15).

**4. The physics models (slides 6, 7, 8, 12).**
- **Motors have mass:** a first-order lag, τ = 40 ms. You get 63% of the asked speed after 40 ms. So lap 1 (standing start) is a little slower than lap 2.
- **Friction circle:** tyres give at most **0.7 g** for braking, accelerating and cornering together. Ask for more and the robot **slides** out of the turn.
- **Corner speed limit:** `v = sqrt(0.7 g x R)`. A tighter corner (smaller R) means a lower top speed. HAIRPINS (R = 120 mm) limit: about 908 mm/s. This is physics, not code.
- **Encoders count wheel turns, not ground.** When the robot slides, the wheels keep turning, so encoders report distance the robot never travelled. That is why this controller ignores them.

**5. Where is the line? A weighted average (slides 9, 14).**
- `pos = sum(w x y) / sum(w)`, where `y` is each sensor's position (13 mm apart) and `w = reading - thr`.
- Sensors below the threshold `thr` are skipped. Subtracting `thr` **keeps the white floor from voting**.
- Because readings ramp smoothly at the tape edge, the position **interpolates between sensors**; it resolves a few mm, not 13 mm steps.

**6. PID steering, and why D matters (slides 15, 18, 20).** `turn = kp x e + ki x i + kd x d`.
- The sensors sit 70 mm ahead of the axle, which gives a "free" lead of 70 mm / v. At higher speed this lead shrinks below the 40 ms motor lag, and **P alone starts to weave**.
- Measured at 1400 mm/s: P only weaves, slides and is about 3.3x slower; **PD is clean**. "The D term is what speed costs."
- D differentiates **noise** too, so the motors "chatter". A low-pass filter on D halves the chatter, but too much filter is a **delay**, and delay is what D was there to cancel.

**7. Smart behaviour (slides 16, 19).**
- **Corner slow-down:** a big error usually means a corner, so lose up to half the speed. It lets the robot survive a faster setting on HAIRPINS.
- **Lost line, near the middle** = probably a **gap**: drive straight (up to 400 ms).
- **Lost line, at an edge** = overshot a corner: **spin toward that side**.
- **Five or more sensors dark** = a **crossing**: hold the last error.

**8. The judge and faults (slides 13, 21).**
- The judge lives in `world.c` because it uses the **truth** (where the robot really is).
- A lap counts only after passing half distance. **DNF** if no sensor sees tape for 1 s, or the robot is more than 150 mm from the line.
- **Centre sensor dead:** the controller thinks the line is lost while it is right underneath.
- **Bright room (ambient +400):** the white floor reads 500 and every sensor votes. Fix: raise `thr` (to 650): calibration, not cleverness.

**9. Sharing data safely (slides 23, 25).**
- Every shared struct has **one writer**; readers copy it whole inside a very short critical section (no tearing).
- The track points are protected by a **mutex**; **priority inheritance** lends the display priority 5 while the world waits for it.
- `$LAP` frames carry a **checksum**, so the leaderboard can trust them. It ranks controllers, not manual drivers.

**10. Timing on the chip (slide 24).** At 48 MHz, the 5 ms world step has a
budget of **240 000 cycles**. Measured on a model: about 84% of it. In a slow
simulator an **overrun guard** gives slow motion instead of a frozen board.

**Remember:**
- SITL: physics in a world task, the controller sees only sensors and returns wheel speeds; `control.c` never changes.
- Steer by wheel-speed difference; tyres limit cornering to `v = sqrt(0.7 g x R)`.
- Line position = weighted average of readings above a threshold.
- At high speed P alone weaves; the D term fixes it, but D also amplifies noise.
- One writer per shared struct; the judge uses the truth the controller never sees.

### Lesson 16 — Robot Navigation: Find the Way Across a Room You Have Never Seen

**What this lesson is about.** A small round robot is dropped into a room it has
never seen and must reach a goal flag. Every mobile robot answers three questions
all the time: *Where am I? What is around me? How do I get there?* The robot and
the room are both simulated on the same Cortex-M0+ ("software in the loop").

**1. Software in the loop: two halves, one contract (slide 2).**
- `world.c` knows the truth (true map, true pose, noise). `nav.c` is the robot.
- They share only two structs: `sensors_t` (world -> robot) and `actuators_t`
  (robot -> world), through one call: `control_step(in, out)`.
- `nav.c` never includes `world.h`. Swap `world.c` for real sensors and `nav.c`
  does not change. That is the whole point.

**2. The world is a little wrong, on purpose (slide 4).** Motors lag 0.1 s,
wheel sizes are slightly off, the gyro has a bias, beams have noise and lose
1 echo in 64. A wall stops the body but **not the wheels**, so a collision also
corrupts odometry. A simulator that is exactly what the code expects teaches nothing.

**3. The layered robot (slide 5).**

| Layer | Job | Kind |
|---|---|---|
| 1 Estimate | wheels + gyro -> pose | |
| 2 Map | beams -> occupancy grid | |
| 3 Plan | A* on the grid | deliberative: slow, clever, only as good as the map |
| 4 Follow | pure pursuit -> v, w | deliberative |
| 5 Protect | brake, back off | reactive: fast, dumb, may override everything above |

Deliberative layers make the robot **smart**; the reactive layer keeps it **alive**.
Like a car's automatic emergency brake under the driver.

**4. Dead reckoning: distance from wheels, heading from the gyro (slides 6-7).**
- Heading from the wheels is bad: a small difference between wheels becomes a
  big heading error, and the robot never arrives (0 of 25 runs).
- The gyro reads a **bias** (4 mrad/s) even when still. Integrated raw, heading
  walks 14 degrees a minute.
- Fix: **stand still for 2 s at start-up** (50 samples) and average the gyro.
  Standing still, the gyro's reading IS its bias. Noise averages down as sqrt(N).
  Every real IMU driver does this.

**5. Occupancy grid in integers (slides 3, 8).**
- Arena = 32 x 14 = 448 cells of 10 cm. One `int8_t` per cell = 448 bytes.
- Each cell is a signed count of evidence: a beam passing through gives **-1**
  (probably floor); the cell where the echo lands gives **+3** (wall).
- v >= +2: wall; v <= -1: floor; otherwise unknown.
- **Resolution is a memory decision**: finer cells = more RAM per array. At 5 cm
  cells the navigation state would be more than the whole chip (slide 3).

**6. Optimism: unknown is assumed free (slide 9).** If unknown cells were walls
there would be no path at all. So the planner treats unknown as floor (small
extra cost 3), drives, discovers walls, and **replans**.

**7. A* planner (slides 10-13).** Take the open cell with the lowest
**f = g + h**. g = cost so far (10 straight, 14 diagonal). h = a guess of the
cost still to go that is **never too high** -> A* returns the cheapest path.
No corner cutting. All integers, no float. The open list size (160 slots) was
**measured, not guessed**; if it fills, the planner says so loudly (slide 13).

**8. Costmap and inflation (slide 11).** Wall = 255 (lethal, never). Next to a
wall +12, two cells away +4, unknown +3, known floor 0. **Inflation** pushes the
plan away from walls so tracking error does not hit them.

**9. Replan and follow (slides 16-17).** Replan when a path cell becomes a
wall, a diagonal step cuts a new wall's corner, or the robot is far from the
path. **Pure pursuit**: pick a "carrot" point one lookahead (220 mm) ahead on
the path and drive the circular arc through it. curvature = 2 sin(alpha) / L.

**10. The reactive brake (slides 18-19).**
- Stop if the nearest echo in the strip ahead is closer than the stopping
  distance: **gap < 25 mm + v^2 / (2a)**. Turning on the spot stays allowed.
- It never looks at the map, so a bad map cannot fool it. Brake off: about 10
  collisions per run; brake on: 0.
- When the plan and the brake disagree (stuck 1.5 s), **the reactive layer wins**
  and vetoes that cell for 20 s; the planner plans around it.

**11. Timing (slides 14-15, 22).** World task (20 ms) has a **higher priority**
than the robot task (40 ms), so physics never waits for a slow plan. A* takes
about 10-11 ms on the M0+. The M0+ has no cycle counter, so `nav_clock()` builds
one from SysTick: ms x 48 000 + how far `VAL` has counted down.

**Remember:**
- Three questions: where am I (estimate), what is around me (map), how do I get there (plan).
- Reactive layer = fast, dumb, safe; it overrides the clever planner when they disagree.
- Calibrate the gyro bias by standing still before moving.
- Plan as if unknown cells are free, then replan when walls appear.
- Every per-cell array costs RAM: grid resolution is a memory decision.

### Lesson 17 — Robot Balancing: PID vs LQR

**What this lesson is about.** A two-wheeled robot balances like an upside-down
pendulum. There is no real robot: a physics model (the "world") runs inside the
chip at 1 kHz, and a controller beside it sees only a gyro, an accelerometer and
a wheel encoder, as a real one would. Three controllers compete: PID on tilt,
cascaded PID, and LQR, whose gains are computed by a Python script.

**1. Software in the loop (SITL) and the contract (slides 1, 2, 27).**
- SITL: the control code is real; only the physics is simulated (the way
  ArduPilot and PX4 are developed).
- The world task runs at 1 kHz (1 ms); the control task at 200 Hz (5 ms).
- The seam is one function: `control_step(const sensors_t *in, actuators_t *out)`.
  In: gyro, accelerometer, encoder, speed command. Out: one motor voltage.
- `control.c` never includes `world.h`. The true tilt lives only in the world.
  Replace the model with real sensors and a motor driver, and `control.c` does
  not change by a line.

**2. Why the robot must drive to balance (slide 3).**
- Gravity tips the body over. Accelerating the wheels forward swings the body
  back upright. This coupling is the robot's only handle.
- To stop falling forward, it must drive forward.

**3. One source of truth: `params.h` (slide 4).** `world.c`, `control.c` and
`lqr.py` all read the same numbers (Python parses the file). So the model, the
firmware and the design can never disagree about the robot.

**4. The motor fights back (slide 5).**
- Back-EMF: a volt buys less torque the faster the wheels already turn.
- The voltage can never exceed the 7.4 V supply. The simulation clips it.

**5. Simulating with no FPU (slide 6).**
- Semi-implicit Euler: update speeds first, then positions from the NEW speeds.
  Plain Euler slowly adds energy (an undriven pendulum swings higher and higher).
- Not RK2: it evaluates the equations twice, so it doubles the CPU time. On the
  Cortex-M0+ every float operation is a library call.

**6. Unstable by nature (slide 7).** Linearised near upright, the state is
x = [x, ẋ, θ, θ̇] and the input u = volts. The pole at +7.04/s means falling
over: a tilt multiplies by e every 142 ms. The control period, 5 ms, is 28 times
shorter, comfortably above 10, so 200 Hz is enough.

**7. Sensors lie; the complementary filter (slides 8, 9, 10).**

| sensor | measures | how it lies |
|---|---|---|
| gyro | tilt *rate* | has a bias; integrate it and the error grows forever |
| accelerometer | tilt (when still) | noise; cannot tell leaning from accelerating |
| encoder | wheel angle *relative to the body* | whole counts only; tilt must be added back |

Formula (slide 9): `θ_est = α (θ_est + gyro·dt) + (1 − α) θ_acc`, with α = 0.98.
Trust the gyro short-term, the accelerometer long-term. Two multiplies.
Gyro only (α = 1): the bias error only grows. Accelerometer only (α = 0): fell.

**8. The three controllers (slides 11–16).**

| controller | sees | gains | result (slide 25) |
|---|---|---|---|
| PID on tilt | θ, ∫θ, θ̇ | hand-tuned | balances but rolls away, falls at 7.8 s |
| cascade | outer: position, speed → lean; inner: lean → volts | hand-tuned | works; settles fastest |
| LQR | all four states at once, `u = −K x` | **computed** by `lqr.py` | takes the biggest push, least voltage |

- PID on tilt knows nothing about wheel position, so nothing restores it
  (eigenvalue at exactly 1). Adding I gives an 89 s swing: "stable is not good".
- Cascade: to go forward you must first lean forward. Tune the inner loop first,
  the outer one several times slower. A too-tight lean clamp (±6°) made it fall:
  windup through the set-point.
- Multiplied out, the cascade is state feedback with nearly the same four gains
  as LQR (slide 15). The difference is how you get the numbers.
- Failsafe (slide 11): tilt past 50° → motor 0 V. It comes **before** any
  control law, so no mode can skip it.

**9. LQR: say what you want, get the gains (slides 16–19).**
- Minimise J = Σ (xᵀQx + uRu). Q = how much each error hurts; R = how much each
  volt costs. Only the ratios matter.
- Raise R → lazier motor, more wander. Raise q_θ → stands straighter.
- `lqr.py` discretises the model, iterates the Riccati equation, checks that all
  closed-loop eigenvalues are inside the unit circle (|z| < 1 = stable).
- `run.sh` fails the test if `params.h` changes and the new K is not pasted.
- LQR is optimal for the cost you wrote, not the one you meant.

**10. The firmware (slides 20–22).**
- Five tasks by priority: world 1 ms, control 5 ms, ui 20 ms, shell, display
  100 ms (lowest).
- One writer per variable: only the world task writes `world_t`; others *ask*
  through requests. Multi-field snapshots are copied inside a short
  `__disable_irq()` section so gyro, accel and encoder come from one instant.
- The M0+ has no cycle counter (no DWT CYCCNT), so TIM14 is a stopwatch:
  48 MHz / (47 + 1) = 1 MHz, one count per µs. `EGR.UG` loads PSC at once.
- The CPU estimate was three times low: soft-float calls are expensive.

**Remember:**
- To stay upright, a balancing robot must drive under its own lean.
- Estimation before control: fuse gyro (short-term) and accelerometer (long-term).
- PID on tilt alone cannot hold position; "stable" is not "good".
- LQR computes all four gains from Q and R; check stability with |z| < 1.
- The failsafe runs before any controller; one task owns each variable.

### Lesson 18 — Robot Competition: A Sumo Tournament Inside the Chip

**What this lesson is about.** Two sumo robots fight in a 77 cm ring, and the
whole fight (ring, motors, tyres, sensors) is simulated inside the firmware.
You write only one robot's brain, `student.c`, and it plays a tournament
against five built-in opponents. The lesson is about contracts, budgets and
determinism: rules that make a result fair and checkable.

**1. Software-in-the-loop (SITL)** (slide 1). The controller is real C code;
the "plant" around it (the world) is simulated, in the same firmware. Five
of six files are not chip-specific and compile on a PC; only `Main.c` is.

**2. The contract: `strategy_step()`** (slide 3).

| | What it is |
|---|---|
| In | `robot_view_t`: only this robot's own sensors. No position, no map. |
| Out | two numbers: `left`, `right` wheel commands, -100..100 % |
| Memory | `strategy_mem_t`: 64 bytes, zeroed at the start of every round |

**3. The memory rule: state only in `*mem`** (slide 4). No globals, no
`static` variables. Why:
- Two copies of the same code (student vs student) must be independent. A
  `static` counter would be shared by both robots.
- A match must repeat from its seed. A global that survives into the next
  match makes the result depend on history.
- Checked mechanically with `nm`: a variable outside `strategy_mem_t` means
  REJECT (slide 24).

**4. Differential drive** (slide 5). Two motors, no steering. Every move is a
pair (left, right).
- Equal forces: drive straight. Opposite forces: spin on the spot.
- Forward force = F_L + F_R. Turning comes from the difference (F_R - F_L).
- Sideways, nothing drives; only tyre grip resists.
- Top speed is 0.8 m/s; above the tyre's grip the wheel slips (slide 6).

**5. Angle matters** (slide 7). A robot can push back only along its wheels.
Sideways grip is weaker (`MU_LAT 0.6` vs `MU_LONG 1.0`). Two equal robots
nose to nose do not move. A robot hit from the side cannot fight back.
Rule: *never let them turn you side-on.* The bump switch (slide 12) tells
you where you are hit: on `BUMP_LEFT`/`BUMP_RIGHT`, turn your nose to it.

**6. Sensors and their limits** (slides 9-11).

| Sensor | Key fact |
|---|---|
| 3 distance cones (left, centre, right) | reach 600 mm; noise, and **3 % of reads miss** (`DIST_NONE`). Do not trust one reading. |
| 4 line (edge) sensors | read white only on the 25 mm border band |
| 2 wheel encoders | measure the **wheel**, not the robot. When the tyre slips, the wheel turns and the robot does not. |

Line arithmetic (slide 10): at 0.8 m/s the robot moves **16 mm per 20 ms**
call: only **1 or 2 reads** on the 25 mm border. **Act on the first read.**
Encoders (slide 11): "commanding forward, wheels stopped" = a stall (pushing match).

**7. The referee: same-instant sensing** (slide 13). Sense both robots, then
think both, then move both. Otherwise robot 1 would see 20 ms into robot
0's future, and one side would win more.

**8. Two rates** (slide 14). Formula: distance per step = speed x period.

| Loop | Period | Why |
|---|---|---|
| physics `world_step()` | 5 ms | contact needs small steps (4 mm at 0.8 m/s) |
| control `strategy_step()` | 20 ms (4 physics steps) | 16 mm per call at top speed |

**9. Determinism** (slide 15). A match must be bit-for-bit identical from its
seed, on chip or PC. How: one random generator per purpose (`xorshift32`),
noise drawn on every read, no state outside the match, no fused
multiply-add. Same seed twice: same hash.

**10. Time budget: 20 000 cycles** (slides 17-18). 20 000 cycles at 48 MHz
is about **417 µs** per `strategy_step()` call. The referee measures every
call and keeps the **worst** one; an entry over budget is rejected. Worst
case, not average: the one missed deadline may be the one that mattered.
The M0+ has no cycle counter, so time is read from SysTick (counts down):
`cycles = ticks x 48 000 + (47 999 - VAL)`.

Speed knob (slide 19): the sim uses at most 14 ms of each 20 ms tick. If the
CPU cannot keep up, the match **slows down; it never skips steps** (skipped
steps would change the result).

**Submitting** (slide 24): the TA re-runs your `student.c` with the same seed
and must get the same `$RESULT` hash. Same strategy, same hash.

**Remember:**
- The brain sees only its own sensors and keeps state only in 64 bytes of `mem`.
- Never be hit side-on: only nose-on can you push back.
- At 16 mm per call you get 1-2 reads on the border: act on the first one.
- Same seed, same result: determinism is what makes the tournament checkable.
- Budget is 20 000 cycles (~417 µs), judged on the worst call, not the average.


---

## 4. Formula and fact sheet

You need very little arithmetic. These are the formulas the decks use; know
what each one *means*.

| Quantity | Formula / fact | Lesson |
|---|---|---|
| Game tick | 20 ms = 50 updates per second | 12 |
| Sideways push from a tilt | a = g · tan θ | 13, 14 |
| Complementary filter | `est = α(est + rate·dt) + (1 − α)·slow`, α = 0.98 | 13, 17 |
| Filter time constant | τ = α · dt / (1 − α) | 13 |
| Error left by a gyro bias, after the filter | bias × τ (a constant, not a ramp) | 13 |
| Loop speeds in a cascade | each loop 5–10× slower than the loop inside it | 14 |
| Differential drive | v = (left + right) / 2; right wheel faster = turn left | 15, 18 |
| Fastest corner | v = √(0.7 g × R): tighter corner, lower speed | 15 |
| Line position | weighted average of the sensors, each weighted by (reading − threshold) | 15 |
| A* | f = g + h; h must never overestimate | 16 |
| LQR | u = −K x; bigger Q = care more about that error; bigger R = use less voltage | 17 |
| Stable (discrete time) | every closed-loop eigenvalue has \|z\| < 1 | 17 |
| Timer as a stopwatch | 48 MHz / (PSC + 1); PSC = 47 gives 1 count per µs | 17 |
| Distance moved between control calls | speed × period | 18 |
| Target | STM32C031C6: Cortex-M0+, 48 MHz, 32 KB flash, 12 KB RAM, **no FPU** and **no cycle counter** | all |

---

## 5. Glossary

| Term | Meaning |
|---|---|
| Actuator | what the controller commands: motor speed, voltage, tilt |
| A* | path search that expands the cell with the lowest f = g + h |
| Alpha-beta filter | predict with a fast sensor, correct with a slow one using two fixed gains |
| Anti-windup | stop integrating while the output is already at its limit |
| Bias | a constant error in a sensor; integrated, it becomes a growing ramp |
| Cascade | a controller whose output is the setpoint of a faster loop inside it |
| Complementary filter | fast part from the gyro + slow part from gravity (or another slow sensor) |
| Dead reckoning | estimating position from wheel distance and heading only |
| Determinism | the same seed and inputs always give the same result |
| Fixed step | the game or simulation advances by the same time step every update |
| Failsafe | a safety rule that overrides every command (disarm, land, return home) |
| Inflation | extra cost near walls in the costmap, so the plan keeps a gap |
| LQR | a controller whose gains are computed from costs Q (errors) and R (effort) |
| Mixer | turns roll, pitch, yaw and throttle into four motor commands |
| Occupancy grid | a map of cells counting evidence: wall or floor |
| PID | P: push in proportion to the error; I: remove a steady offset; D: damp |
| Reactive layer | a fast, simple safety layer (the brake) that overrides the planner |
| RTL | return to launch: fly home, then land |
| Saturation | asking an actuator for more than it can give |
| SITL | software-in-the-loop: real control code, simulated world |
| Spiral of death | a loop that is too far behind to ever catch up |
| Telemetry | data frames (`$...*CS`) sent to the PC for logging and display |

---

## 6. Practice problems, with answers

These are like the exam questions in kind and difficulty, but they are not
the exam's questions. Try each one before reading the answer.

**P1 (12).** The `$SCORE` line carries a two-digit hex checksum. What can it
catch, and what can it not catch?

**P2 (13).** The failsafe is written `!(x < 35)` instead of `x > 35`. Why?

**P3 (13).** One sign in the mixer is flipped. Does the drone drift slowly, or
something worse?

**P4 (14).** The drone reports one error and is judged on another. Which is
which?

**P5 (15).** Why does the judge (which counts laps) live in `world.c`, not in
`control.c`?

**P6 (15).** When the robot slides sideways in a corner, why are its encoders
wrong?

**P7 (16).** The reactive brake never reads the map. Why is that good?

**P8 (17).** The robot measures how long a step takes with TIM14, not with a
CPU cycle counter. Why?

**P9 (17).** A tilt left alone grows e-fold every 142 ms. Why is a 5 ms
control period enough?

**P10 (18).** The same match is run twice with the same seed. What should be
the same?

**P11 (18).** The CPU cannot keep up with the match. Why does the match slow
down instead of skipping steps?

**P12 (15, 18).** Left wheel 300 mm/s, right wheel 300 mm/s; then left
300 mm/s, right −300 mm/s. What does the robot do in each case?

### Answers

**A1.** It catches **accidents** — a mistyped digit, a cut line. It does not
catch **cheating**: anyone can compute a checksum for a fake score
(slide 26: "Two hex digits detect accidents, not intent").

**A2.** Every comparison with NaN is false. `x > 35` is false for NaN, so a
broken sensor would pass; `!(x < 35)` is true for NaN, so it is caught
(slide 18).

**A3.** Worse. Every correction now pushes the wrong way: positive feedback
"does not drift — it runs away", and the drone crashes in under a second
(slide 15).

**A4.** It reports the **seen** error (estimate − setpoint), the only one it
knows, and is judged on the **true** error (truth − setpoint), what a person
on the ground sees (slide 14).

**A5.** The judge needs the truth — where the robot really is — and the
controller is never told that (slide 13).

**A6.** The wheels keep turning while the robot slides sideways, so the
encoders count distance the robot never travelled (slide 8).

**A7.** A wrong map cannot fool it. It looks only at the range sensors right
now, so it still stops the robot when the map is wrong (slide 18).

**A8.** The Cortex-M0+ has no cycle counter (`DWT->CYCCNT` exists only on M3
and up). TIM14 at PSC = 47 counts once per µs (slide 21).

**A9.** 5 ms is 28 times shorter than 142 ms, so the controller acts many
times before a tilt can grow much (slide 7).

**A10.** Everything: a match is bit-for-bit identical from its seed. That is
what makes the tournament fair and a change in result meaningful (slide 15).

**A11.** Skipped steps would change the result, so a slow PC or a slow
simulator would change who wins. Slowing down keeps the match identical
(slide 19).

**A12.** Equal speeds: straight ahead at (300 + 300) / 2 = 300 mm/s.
Opposite speeds: forward speed (300 − 300) / 2 = 0, so it **spins on the
spot** (lesson 15 slide 5, lesson 18 slide 5).

---

## 7. How to prepare

1. **Learn the table in section 2** ("the ideas that come back"). Most
   questions are one of those ideas applied to one machine.
2. **Read each lesson's notes in section 3**, then its "Remember" lines out
   loud without looking.
3. **For every lesson, be able to say:** what the controller sees, what it
   commands, what can go wrong, and which rule or failsafe stops it.
4. **Re-read the slides each section names.** You do not need the
   measured-number tables; you need the sentence under each table that says
   what it means.
5. **Do the practice problems in section 6** without looking at the answers.
6. **Bring:** a blue or black pen. Nothing else is allowed on the desk.

Good luck.
