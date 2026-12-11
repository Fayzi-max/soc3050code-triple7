"""
l19_triple7.py - team Triple 7's final project, ARM4: a 4-joint robot arm with
teach-and-replay (projects2026_arm/19_Project_triple7/app.c).  Two frames:

    $ROBO,<ms>,<base>,<shoulder>,<elbow>,<grip>,<mode>,<run>,<wp>,<idx>,<speed>   10 Hz
          angles in deci-degrees; mode 0 = A (base/shoulder), 1 = B (grip/elbow);
          run 0 JOG, 1 PLAY, 2 HOME; wp = waypoints recorded, idx = the one replay
          is heading to; speed in deg/s (knob)
    $SYS,<ms>,<idle per mille>,<switches>,<i2c errors>,<oled bytes>,<feeds>      1 Hz

Left, large: the arm from the SIDE, in its own plane, with the same geometry as
app_draw() (shoulder 0 = forward, 90 = up; forearm direction = shoulder + elbow
- 90; gripper 10 deg open .. 90 closed), the wrist's last few seconds as a
trail.  Right, top: the arm from ABOVE (base 0 = right, 180 = left) with the
reach the side view implies; below it the state, the joints as strip charts and
the $SYS health line.

Waypoints are not in $ROBO, only their count, so the view keeps the pose it saw
when the count went up as a "ghost".  Those are what the station saw, not read
back from the board; they vanish when the count drops (A held = clear).
"""

import math
import time
from collections import deque

from .base import BG, COLOURS, DIM, FG, GRID, Strip, View, num

L1, L2 = 20.0, 17.0             # app.c: upper arm, forearm (OLED px; only the ratio matters)
JAW = 6.0                       # app.c: gripper jaw length
JMIN = (0, 15, 20, 10)        # app.c limits, whole degrees: base, shoulder, elbow, grip
JMAX = (180, 165, 160, 90)
RUN = ("JOG", "PLAY", "HOME")
RUN_COL = (COLOURS[0], COLOURS[2], COLOURS[1])
MODE = ("A: stick X = base, Y = shoulder", "B: stick X = gripper, Y = elbow")
TRAIL_S = 4.0
BAD = "#f07178"
GOOD = "#9ad36a"
ARM = "#d8dee9"
GHOST = "#3d4a59"


def ints(f, n):
    if len(f) < n:
        return None
    v = [num(x) for x in f[:n]]
    return None if any(not isinstance(x, int) for x in v) else v


def pose(sh, el):
    """Elbow and wrist in the arm's plane (x forward, z up), from degrees."""
    a1 = math.radians(sh)
    a2 = math.radians(sh + el - 90)
    ex, ez = L1 * math.cos(a1), L1 * math.sin(a1)
    return (ex, ez), (ex + L2 * math.cos(a2), ez + L2 * math.sin(a2)), a2


class Triple7(View):
    name = "triple7"
    title = "Lesson 19 - Triple 7: ARM4 robot arm"
    frames = ("ROBO", "SYS")
    layout = "view"
    help = ("arrows = jog, s = switch joint pair, a = record pose (hold: clear), "
            "b = replay / home, 1-5 = speed;  shell: stats, health, quiet, loud")

    def __init__(self, canvas, station):
        super().__init__(canvas, station)
        self.r = None                    # [ms, b, s, e, g, mode, run, wp, idx, speed]
        self.r_t = None
        self.trail = deque()             # (t, x, z) of the wrist
        self.ghosts = []                 # [b, s, e, g] in degrees, as the station saw them
        self.joints = Strip(["base", "shoulder", "elbow", "grip"], span=20, lo=0, hi=180, unit="°")
        self.sys = None
        self.sys_t = None
        self.feeds = None                # watchdog feeds per second
        self.bad = 0
        self.restarts = 0

    # ---- frames ------------------------------------------------------------
    def frame(self, name, f, t):
        if name == "ROBO":
            v = ints(f, 10)
            if v is None:
                self.bad += 1
                return
            if self.r is not None and v[0] < self.r[0]:      # board reset
                self.restarts += 1
                self.trail.clear()
                self.ghosts = []
            deg = [x / 10 for x in v[1:5]]
            wp = v[7]
            if wp == 0:
                self.ghosts = []
            elif wp > len(self.ghosts):                       # a pose was just recorded
                while len(self.ghosts) < wp - 1:              # missed ones: unknown
                    self.ghosts.append(None)
                self.ghosts.append(deg)
            elif wp < len(self.ghosts):
                self.ghosts = self.ghosts[:wp]
            self.r, self.r_t = v, t
            _, (wx, wz), _ = pose(deg[1], deg[2])
            self.trail.append((t, wx, wz))
            while self.trail and self.trail[0][0] < t - TRAIL_S:
                self.trail.popleft()
            self.joints.add(t, base=deg[0], shoulder=deg[1], elbow=deg[2], grip=deg[3])
        elif name == "SYS":
            v = ints(f, 6)
            if v is None:
                self.bad += 1
                return
            p = self.sys
            if p is not None and v[0] > p[0] and v[5] >= p[5]:
                self.feeds = (v[5] - p[5]) * 1000.0 / (v[0] - p[0])
            self.sys, self.sys_t = v, t

    # ---- drawing -----------------------------------------------------------
    def draw(self):
        c, w, h = self.c, self.w, self.h
        c.delete("all")
        c.configure(bg=BG)
        if self.r is None:
            c.create_text(w / 2, h / 2, fill=DIM, font=self.fnt(18, True),
                          text="waiting for $ROBO ...  (quiet?  type loud)")
            return
        ms, b, s, e, g, mode, run, wp, idx, speed = self.r
        deg = (b / 10, s / 10, e / 10, g / 10)

        # header
        hf = self.fnt(22, True)
        c.create_text(14, 10, anchor="nw", fill=RUN_COL[run % 3], font=hf, text=RUN[run % 3])
        c.create_text(14 + hf[1] * 4, 16, anchor="nw", fill=FG, font=self.fnt(13),
                      text=f"mode {MODE[mode & 1]}")
        c.create_text(w - 14, 14, anchor="ne", fill=DIM, font=self.fnt(13), text=f"{ms / 1000:8.1f} s")
        if time.monotonic() - self.r_t > 1.0:
            c.create_text(w - 14, 14 + self.fnt(13)[1] * 2, anchor="ne", fill=BAD, font=self.fnt(11),
                          text=f"no $ROBO for {time.monotonic() - self.r_t:.0f} s - quiet, or a task hung?")
        top = 14 + hf[1] * 2 + 10

        lw = int(w * 0.6)
        self._side(10, top, lw - 20, h - top - 10, deg, mode, run, wp, idx)
        rx = lw
        rw = w - lw - 10
        th = min(int((h - top) * 0.45), rw)
        self._top(rx, top, rw, th, deg)
        self._panel(rx, top + th + 10, rw, h - top - th - 20, deg, mode, run, wp, idx, speed)

    def _side(self, x0, y0, w, h, deg, mode, run, wp, idx):
        c = self.c
        c.create_rectangle(x0, y0, x0 + w, y0 + h, outline=GRID)
        c.create_text(x0 + 8, y0 + 6, anchor="nw", fill=DIM, font=self.fnt(12), text="SIDE  (the arm's own plane)")
        reach = L1 + L2 + JAW
        k = min(w / (2 * reach + 8), h / (reach + 14))       # px per unit; arm can reach behind
        ox, oy = x0 + w / 2, y0 + h - 12 - 9 * k

        def P(x, z):
            return ox + x * k, oy - z * k

        # floor, base block, reach circle
        c.create_line(x0 + 10, oy + 9 * k, x0 + w - 10, oy + 9 * k, fill=DIM, width=2)
        c.create_rectangle(ox - 6 * k, oy + 2 * k, ox + 6 * k, oy + 9 * k, fill="#2a333d", outline=DIM)
        c.create_arc(ox - (L1 + L2) * k, oy - (L1 + L2) * k, ox + (L1 + L2) * k, oy + (L1 + L2) * k,
                     start=0, extent=180, style="arc", outline=GRID, dash=(3, 4))
        # shoulder limits
        for a in (JMIN[1], JMAX[1]):
            c.create_line(*P(0, 0), *P(L1 * 0.5 * math.cos(math.radians(a)), L1 * 0.5 * math.sin(math.radians(a))),
                          fill=GRID, dash=(2, 3))

        # ghosts of recorded poses
        for i, gp in enumerate(self.ghosts):
            if gp is None:
                continue
            (gx, gz), (wx, wz), _ = pose(gp[1], gp[2])
            col = COLOURS[2] if run == 1 and i == idx else GHOST
            c.create_line(*P(0, 0), *P(gx, gz), *P(wx, wz), fill=col, width=max(2, int(k * 0.8)), dash=(6, 4))
            c.create_text(*P(wx, wz + 2.5), fill=col, font=self.fnt(11, True), text=str(i + 1))

        # trail of the wrist
        pts = []
        for _, tx, tz in self.trail:
            pts += P(tx, tz)
        if len(pts) >= 4:
            c.create_line(*pts, fill=COLOURS[0], width=2, dash=(4, 3))

        # the arm
        (ex, ez), (wx, wz), a2 = pose(deg[1], deg[2])
        act = [False] * 4
        if run == 0:
            act = [mode == 0, mode == 0, mode == 1, mode == 1]
        col = [COLOURS[1] if a else ARM for a in act]
        c.create_line(*P(0, 0), *P(ex, ez), fill=col[1], width=max(4, int(k * 2.2)), capstyle="round")
        c.create_line(*P(ex, ez), *P(wx, wz), fill=col[2], width=max(3, int(k * 1.6)), capstyle="round")
        spread = math.radians((90 - deg[3]) / 2 + 5)          # app.c: 40 deg open .. 0 closed, +5
        for sgn in (1, -1):
            jx = wx + JAW * math.cos(a2 + sgn * spread)
            jz = wz + JAW * math.sin(a2 + sgn * spread)
            c.create_line(*P(wx, wz), *P(jx, jz), fill=col[3], width=max(2, int(k)), capstyle="round")
        for (px, pz), r in (((0, 0), 2.2), ((ex, ez), 1.8), ((wx, wz), 1.3)):
            X, Y = P(px, pz)
            c.create_oval(X - r * k, Y - r * k, X + r * k, Y + r * k, fill=BG, outline=ARM, width=2)

        # angle labels at the joints
        f = self.fnt(12, True)
        X, Y = P(0, 0)
        c.create_text(X + 3 * k, Y + 1, anchor="w", fill=col[1], font=f, text=f"S {deg[1]:.0f}°")
        X, Y = P(ex, ez)
        c.create_text(X + 3 * k, Y - 2 * k, anchor="w", fill=col[2], font=f, text=f"E {deg[2]:.0f}°")
        X, Y = P(wx, wz)
        c.create_text(X, Y + 4 * k, anchor="n", fill=col[3], font=f, text=f"G {deg[3]:.0f}°")
        c.create_text(x0 + w - 8, y0 + 6, anchor="ne", fill=DIM, font=self.fnt(11),
                      text=f"wrist  {wx / (L1 + L2) * 100:+4.0f} % forward  {wz / (L1 + L2) * 100:+4.0f} % up")

    def _top(self, x0, y0, w, h, deg):
        c = self.c
        c.create_rectangle(x0, y0, x0 + w, y0 + h, outline=GRID)
        c.create_text(x0 + 8, y0 + 6, anchor="nw", fill=DIM, font=self.fnt(12), text="TOP  (base)")
        R = L1 + L2                                           # full circle: the arm can reach behind
        k = min((w - 20) / (2 * R + 8), (h - 30) / (2 * R + 8))
        ox, oy = x0 + w / 2, y0 + 18 + h / 2
        c.create_oval(ox - R * k, oy - R * k, ox + R * k, oy + R * k, outline=GRID, width=2)
        c.create_line(ox - R * k, oy, ox + R * k, oy, fill=GRID, dash=(2, 3))
        for d in range(0, 181, 30):                           # the base's range, 0 .. 180
            a = math.radians(d)
            c.create_line(ox + R * k * math.cos(a), oy - R * k * math.sin(a),
                          ox + (R - 2) * k * math.cos(a), oy - (R - 2) * k * math.sin(a), fill=DIM)
            c.create_text(ox + (R + 3) * k * math.cos(a), oy - (R + 3) * k * math.sin(a),
                          fill=DIM, font=self.fnt(9), text=f"{d}")
        for gp in self.ghosts:
            if gp is None:
                continue
            _, (wx, _), _ = pose(gp[1], gp[2])
            a = math.radians(gp[0])
            c.create_oval(ox + wx * k * math.cos(a) - 4, oy - wx * k * math.sin(a) - 4,
                          ox + wx * k * math.cos(a) + 4, oy - wx * k * math.sin(a) + 4, outline=GHOST, width=2)
        (ex, _), (wx, _), _ = pose(deg[1], deg[2])            # horizontal reach of elbow and wrist
        a = math.radians(deg[0])
        ca, sa = math.cos(a), math.sin(a)
        c.create_line(ox, oy, ox + ex * k * ca, oy - ex * k * sa, fill=ARM, width=max(4, int(k * 2)), capstyle="round")
        c.create_line(ox + ex * k * ca, oy - ex * k * sa, ox + wx * k * ca, oy - wx * k * sa,
                      fill=ARM, width=max(3, int(k * 1.4)), capstyle="round")
        c.create_oval(ox - 2.5 * k, oy - 2.5 * k, ox + 2.5 * k, oy + 2.5 * k, fill="#2a333d", outline=ARM, width=2)
        c.create_text(x0 + w - 8, y0 + 6, anchor="ne", fill=FG, font=self.fnt(13, True), text=f"B {deg[0]:.0f}°")

    def _panel(self, x0, y0, w, h, deg, mode, run, wp, idx, speed):
        c = self.c
        f = self.fnt(12)
        lh = f[1] * 2
        rows = [("speed", f"{speed} deg/s  (knob)", FG),
                ("waypoints", f"{wp} / 8" + (f"   heading to {idx + 1}" if run == 1 else ""), FG)]
        lims = [n for n, d, lo, hi in zip("BSEG", deg, JMIN, JMAX) if d <= lo + 0.05 or d >= hi - 0.05]
        rows.append(("at a limit", " ".join(lims) or "-", BAD if lims else DIM))
        if self.sys is not None:
            stale = time.monotonic() - self.sys_t > 2.5
            fd = f"{self.feeds:.1f}/s" if self.feeds is not None else "-"
            rows.append(("health", f"idle {self.sys[1] / 10:.0f} %  wdog {fd}  I2C err {self.sys[3]}",
                         BAD if stale or self.sys[3] or self.feeds == 0 else GOOD))
        if self.bad or self.restarts:
            rows.append(("note", f"bad frames {self.bad}  resets {self.restarts}", BAD))
        y = y0
        for label, text, col in rows:
            c.create_text(x0, y, anchor="nw", fill=DIM, font=f, text=label)
            c.create_text(x0 + f[1] * 9, y, anchor="nw", fill=col, font=f, text=text)
            y += lh
        if y0 + h - y > 60:
            self.joints.draw(c, x0, y + 4, w, y0 + h - y - 4, "joints (deg)", font=self.fnt(10))
