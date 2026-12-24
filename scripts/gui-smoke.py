#!/usr/bin/env python3
"""End-to-end QEMU smoke test for the Cheater OS + Velocity desktop.

Boots build/image/esp.img with OVMF, the serial console redirected to
build/logs/qemu-gui-serial.log and the QEMU human monitor on a Unix socket.
It then drives the real PS/2 keyboard/mouse through the monitor, captures
screenshots with `screendump`, verifies the serial markers and checks pixels
in the captured framebuffer to confirm that input actually changed the UI.

Evidence is written under build/logs/gui-*.png and build/logs/qemu-gui-serial.log.
Run with: make image && python3 scripts/gui-smoke.py
"""
from __future__ import annotations

import os
import shutil
import socket
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOGS = os.path.join(ROOT, "build", "logs")
IMAGE = os.path.join(ROOT, "build", "image", "esp.img")
VARS_SRC = os.path.join(ROOT, "build", "image", "OVMF_VARS.fd")
VARS_RUN = "/tmp/cheater-gui-vars.fd"
SERIAL = os.path.join(LOGS, "qemu-gui-serial.log")
MON_SOCK = "/tmp/cheater-velocity-mon.sock"
SHOT_DIR = "/tmp/cheater-velocity-shots"

FOCUS_RED = (255, 95, 87)         # focused close light 0xFF5F57
INACTIVE_LIGHT = (201, 198, 194)  # inactive light traffic light 0xC9C6C2
TITLE_DARK = (47, 49, 52)         # focused dark Terminal titlebar at row 17
SIDEBAR = (232, 230, 230)         # Finder-style sidebar 0xE8E6E6
SETTINGS_BG = (244, 241, 238)     # Settings background 0xF4F1EE
SUNSET = (240, 181, 131)          # Sunset wallpaper corner pixel
ORANGE = (242, 107, 29)           # Cheater orange accent 0xF26B1D
CURSOR_PIXEL = (250, 248, 244)    # 0xFAF8F4 arrow fill

KEY_NAMES = {
    " ": "spc", "-": "minus", "=": "equal", "/": "slash", ".": "dot",
    ",": "comma", ";": "semicolon", "'": "apostrophe", "[": "bracket_left",
    "]": "bracket_right", "\\": "backslash", "`": "grave_accent",
    "_": "shift-minus", ":": "shift-semicolon", "?": "shift-slash",
    ">": "shift-dot", "<": "shift-comma", "!": "shift-1", "@": "shift-2",
    "#": "shift-3", "$": "shift-4", "%": "shift-5", "^": "shift-6",
    "&": "shift-7", "*": "shift-8", "(": "shift-9", ")": "shift-0",
}


class Failure(Exception):
    pass


def qemu_share() -> str:
    for p in ("/usr/local/share/qemu", "/opt/homebrew/share/qemu",
              "/usr/local/Cellar/qemu", "/opt/homebrew/Cellar/qemu"):
        if os.path.isfile(os.path.join(p, "edk2-x86_64-code.fd")):
            return p
    raise Failure("edk2-x86_64-code.fd not found")


class Monitor:
    """Persistent QEMU human-monitor connection over a Unix socket."""

    PROMPT = b"(qemu) "

    def __init__(self, path: str, timeout: float = 5.0):
        self.path = path
        self.timeout = timeout
        self.buf = b""
        end = time.time() + timeout
        while True:
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            s.settimeout(2.0)
            try:
                s.connect(self.path)
                break
            except OSError:
                s.close()
                if time.time() > end:
                    raise
                time.sleep(0.1)
        self.sock = s
        # Discard the monitor greeting/banner, if any.
        self.sock.settimeout(0.1)
        try:
            self.sock.recv(65536)
        except socket.timeout:
            pass
        self.sock.settimeout(2.0)

    def cmd(self, line: str) -> str:
        self.sock.sendall((line + "\n").encode())
        end = time.time() + self.timeout
        while self.PROMPT not in self.buf:
            if time.time() > end:
                raise Failure(f"monitor timeout after {line!r}")
            try:
                chunk = self.sock.recv(65536)
            except socket.timeout:
                continue
            if not chunk:
                raise Failure(f"monitor connection closed after {line!r}")
            self.buf += chunk
        i = self.buf.find(self.PROMPT)
        out = self.buf[:i]
        self.buf = self.buf[i + len(self.PROMPT):]
        return out.decode("utf-8", "replace")


# ---- PPM inspection helpers -------------------------------------------------

def load_ppm(path: str):
    data = open(path, "rb").read()
    # QEMU writes "P6\n<w> <h>\n255\n<rgb bytes>"
    parts = data.split(b"\n", 3)
    if len(parts) != 4 or parts[0] != b"P6" or parts[2] != b"255":
        raise Failure(f"{path}: not an 8-bit binary PPM")
    w, h = (int(v) for v in parts[1].split())
    body = parts[3]
    if len(body) != w * h * 3:
        raise Failure(f"{path}: wrong PPM body size")
    return w, h, body


def pixel(img, x: int, y: int):
    _, _, body = img
    i = (y * 1280 + x) * 3
    return (body[i], body[i + 1], body[i + 2])


def region_hash(img, x0: int, y0: int, x1: int, y1: int) -> int:
    _, _, body = img
    h = 2166136261
    for y in range(y0, y1):
        start = (y * 1280 + x0) * 3
        end = (y * 1280 + x1) * 3
        for b in body[start:end]:
            h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def region_avg(img, x0: int, y0: int, x1: int, y1: int) -> float:
    _, _, body = img
    total = 0
    for y in range(y0, y1):
        start = (y * 1280 + x0) * 3
        end = (y * 1280 + x1) * 3
        total += sum(body[start:end])
    return total / ((x1 - x0) * (y1 - y0) * 3)


class GuiTest:
    def __init__(self) -> None:
        os.makedirs(LOGS, exist_ok=True)
        os.makedirs(SHOT_DIR, exist_ok=True)
        for name in os.listdir(SHOT_DIR):
            if name.endswith(".ppm"):
                os.unlink(os.path.join(SHOT_DIR, name))
        for name in os.listdir(LOGS):
            if name.startswith("gui-") and name.endswith(".png"):
                os.unlink(os.path.join(LOGS, name))
        if os.path.exists(MON_SOCK):
            os.unlink(MON_SOCK)
        if os.path.exists(SERIAL):
            os.unlink(SERIAL)
        self.proc = None
        self.qlog = None
        self.mon = None
        self.shots = []
        self.imgs = {}
        self.pointer = (640, 400)  # velocityd starts the cursor at screen centre
        self.serial_start = 0

    # -- boot/teardown -------------------------------------------------------
    def start(self) -> None:
        if not os.path.isfile(IMAGE):
            raise Failure(f"missing {IMAGE}; run make image first")
        share = qemu_share()
        code = os.path.join(share, "edk2-x86_64-code.fd")
        # Private NVRAM copy so test runs do not mutate the build image state.
        if os.path.isfile(VARS_SRC):
            shutil.copyfile(VARS_SRC, VARS_RUN)
        else:
            shutil.copyfile(os.path.join(share, "edk2-i386-vars.fd"), VARS_RUN)
        qemu = shutil.which("qemu-system-x86_64") or "/usr/local/bin/qemu-system-x86_64"
        args = [
            qemu, "-machine", "q35", "-m", "2048", "-smp", "1", "-cpu", "Haswell",
            "-drive", f"if=pflash,format=raw,readonly=on,file={code}",
            "-drive", f"if=pflash,format=raw,file={VARS_RUN}",
            "-drive", f"format=raw,file={IMAGE}",
            "-display", "none",
            "-serial", f"file:{SERIAL}",
            "-monitor", f"unix:{MON_SOCK},server,nowait",
            "-no-reboot",
        ]
        self.qlog = open(os.path.join(LOGS, "qemu-gui-stderr.log"), "w")
        print("Booting Cheater OS in QEMU (OVMF + ESP image)...")
        self.proc = subprocess.Popen(args, stdout=self.qlog, stderr=subprocess.STDOUT)
        t0 = time.time()
        if not self.wait_log("cheater-init: PID 1", 90):
            raise Failure("cheater-init did not start within 90s")
        if not self.wait_log("velocityd: Velocity desktop ready", 45):
            raise Failure("velocityd never reported ready (did it crash?)")
        # Let the first frame reach the framebuffer and the shell settle.
        time.sleep(1.2)
        print(f"  boot + desktop ready in {time.time() - t0:.1f}s")

        serial = self.serial_text()
        for marker in ("cheaterfb: /dev/fb0 1280x800",
                       "cheaterinput: /dev/input0 PS/2 ready",
                       "velocityd: Velocity desktop ready (1280x800 XRGB",
                       "cheater-init: starting /bin/csh-cheater"):
            if marker not in serial:
                raise Failure(f"missing serial marker: {marker}")
        self.mon = Monitor(MON_SOCK)

    def stop(self) -> None:
        if self.proc is not None:
            try:
                self.proc.terminate()
                self.proc.wait(timeout=5)
            except Exception:
                self.proc.kill()
        if self.qlog is not None:
            self.qlog.close()

    # -- serial --------------------------------------------------------------
    def serial_text(self) -> str:
        try:
            with open(SERIAL, "rb") as f:
                return f.read().decode("utf-8", "replace")
        except OSError:
            return ""

    def wait_log(self, marker: str, timeout: float) -> bool:
        end = time.time() + timeout
        while time.time() < end:
            if self.proc is not None and self.proc.poll() is not None:
                return False
            if marker in self.serial_text():
                return True
            time.sleep(0.2)
        return False

    # -- monitor input -------------------------------------------------------
    def key(self, name: str) -> None:
        self.mon.cmd(f"sendkey {name}")
        time.sleep(0.03)

    def type_text(self, text: str) -> None:
        for ch in text:
            if ch in KEY_NAMES:
                self.key(KEY_NAMES[ch])
            elif ch.isalnum():
                self.key(ch.lower() if ch.islower() else "shift-" + ch.lower())
            else:
                raise Failure(f"no key mapping for {ch!r}")

    def enter(self, cmd: str, settle: float = 0.45) -> None:
        self.type_text(cmd)
        self.key("ret")
        time.sleep(settle)

    def find_cursor(self, label: str = "cursor-probe"):
        """Locate the pointer by its arrow-fill pixels in the framebuffer.

        velocityd draws the cursor arrow tip at exactly (mouse_x, mouse_y) in
        0xFAF8F4, a colour no other Velocity element uses, so the tip position
        can be recovered from a screendump.
        """
        img = self.grab(label)
        _, _, body = img
        needle = bytes(CURSOR_PIXEL)
        pts = []
        start = 0
        while True:
            i = body.find(needle, start)
            if i < 0:
                break
            start = i + 1
            if i % 3 != 0:
                continue
            p = i // 3
            pts.append((p % 1280, p // 1280))
        if not pts:
            return None
        # The arrow fill is a compact blob; ignore any stray exact-colour
        # pixel elsewhere on screen by keeping the largest local cluster.
        best = []
        for x, y in pts:
            cluster = [q for q in pts if abs(q[0] - x) <= 14 and abs(q[1] - y) <= 22]
            if len(cluster) > len(best):
                best = cluster
        return (min(p[0] for p in best), min(p[1] for p in best))

    def move_to(self, x: int, y: int, settle: float = 0.12) -> None:
        """Move the PS/2 pointer in small relative steps and confirm arrival.

        Large/rapid PS/2 bursts overflow the emulated i8042 buffer while the
        compositor is busy painting, so motion is sent as <=48px steps paced
        to the renderer.  The final position is then read back from the
        cursor pixels in the framebuffer; if a step was lost, the remaining
        delta is computed from the real pointer position and sent again.
        This gives exact clicks and verifies end-to-end PS/2 mouse input.
        """
        for _ in range(8):
            pos = self.find_cursor()
            if pos is None:
                raise Failure("mouse pointer is not visible on screen")
            if pos == (x, y):
                break
            cx, cy = pos
            while (cx, cy) != (x, y):
                dx = max(-48, min(48, x - cx))
                dy = max(-48, min(48, y - cy))
                self.mon.cmd(f"mouse_move {dx} {dy}")
                cx += dx
                cy += dy
                time.sleep(0.14)
            time.sleep(0.10)
        else:
            raise Failure(f"mouse pointer did not reach ({x}, {y})")
        self.pointer = (x, y)
        time.sleep(settle)

    def park(self, settle: float = 0.25) -> None:
        """Move the pointer to an inert desktop corner (no hover effects)."""
        self.move_to(1270, 790, settle)
        # parking itself creates a mouse event; wait for the redraw
        time.sleep(0.15)

    def click(self, settle: float = 0.4) -> None:
        self.mon.cmd("mouse_button 1")
        time.sleep(0.12)
        self.mon.cmd("mouse_button 0")
        time.sleep(settle)

    def click_at(self, x: int, y: int, settle: float = 0.4) -> None:
        self.move_to(x, y)
        self.click(settle)

    def shot(self, name: str) -> None:
        ppm = os.path.join(SHOT_DIR, name + ".ppm")
        png = os.path.join(LOGS, name + ".png")
        self.grab(name)
        if not os.path.isfile(ppm):
            raise Failure(f"screendump did not produce {ppm}")
        subprocess.run(["sips", "-s", "format", "png", ppm, "--out", png],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.shots.append(png)
        w, h, _ = self.imgs[name]
        if (w, h) != (1280, 800):
            raise Failure(f"{name}: screenshot is {w}x{h}, expected 1280x800")
        print(f"  screenshot: build/logs/{name}.png")

    def grab(self, label: str):
        """Capture the current frame without saving a PNG deliverable."""
        ppm = os.path.join(SHOT_DIR, label + ".ppm")
        if os.path.exists(ppm):
            os.unlink(ppm)
        self.mon.cmd(f"screendump {ppm}")
        # QEMU writes the PPM from its main loop; wait until the whole file
        # (1280x800x3 bytes plus the header) is present before parsing it.
        img = None
        err = None
        end = time.time() + 8.0
        while time.time() < end:
            if (os.path.isfile(ppm) and
                    os.path.getsize(ppm) >= 1280 * 800 * 3):
                try:
                    img = load_ppm(ppm)
                    break
                except Failure as exc:
                    err = exc
            time.sleep(0.02)
        if img is None:
            raise Failure(f"screendump did not produce a complete {ppm}: {err}")
        self.imgs[label] = img
        return img

    def img(self, name: str):
        return self.imgs[name]


def expect(cond: bool, msg: str) -> None:
    if not cond:
        raise Failure(msg)
    print(f"  [ok] {msg}")


def run(t: GuiTest) -> None:
    # 1. Startup desktop: Welcome (inactive) + focused Terminal, three desktop
    # icons on the right and the floating dock at the bottom.
    t.park()
    t.shot("gui-01-startup")
    startup = t.img("gui-01-startup")
    expect(pixel(startup, 900, 365) == TITLE_DARK,
           "startup: focused Terminal title bar drawn at (900,365)")
    expect(pixel(startup, 597, 365) == FOCUS_RED,
           "startup: focused close light fill drawn at (597,365)")
    expect(pixel(startup, 61, 105) == INACTIVE_LIGHT,
           "startup: Welcome title bar lights are inactive")
    expect(pixel(startup, 300, 700) == SUNSET,
           "startup: procedural Sunset wallpaper paints pixel (300,700)")
    expect(pixel(startup, 640, 10) == (241, 215, 200),
           "startup: translucent PureDarwin menu bar over the wallpaper")

    # 2. Terminal: help output, then real VFS commands and error handling.
    term_box = (592, 392, 1240, 690)
    t.enter("help")
    t.shot("gui-02-terminal-help")
    expect(region_hash(t.img("gui-02-terminal-help"), *term_box) !=
           region_hash(startup, *term_box),
           "terminal: 'help' painted output into the window")

    for cmd in ("ls /", "cat /etc/cheater-release", "cheaterfetch",
                "date", "echo hello velocity", "boguscmd"):
        t.enter(cmd)
    t.shot("gui-03-terminal-output")
    expect(region_hash(t.img("gui-03-terminal-output"), *term_box) !=
           region_hash(t.img("gui-02-terminal-help"), *term_box),
           "terminal: ls/cat/cheaterfetch/echo/error output updated the screen")

    # 3. Dock hover tooltip + Files app.
    t.move_to(553, 762)
    t.shot("gui-04-dock-hover-files")
    expect(region_hash(t.img("gui-04-dock-hover-files"), 518, 696, 592, 733) !=
           region_hash(startup, 518, 696, 592, 733),
           "dock: hovering the Files icon draws its tooltip")
    t.click()
    t.park()
    t.shot("gui-05-files-root")
    root_img = t.img("gui-05-files-root")
    list_box = (450, 170, 1010, 640)
    status_box = (445, 656, 1015, 677)
    expect(pixel(root_img, 277, 95) == FOCUS_RED,
           "dock: clicking Files opened the focused Files window")
    expect(pixel(root_img, 270, 640) == SIDEBAR,
           "files: Finder-style sidebar background at (270,640)")
    expect(region_hash(root_img, *list_box) !=
           region_hash(startup, *list_box),
           "files: root directory grid stands in for the desktop behind it")

    # Sidebar "System" (/etc) row at screen y 170..192.
    t.click_at(348, 181)
    t.park()
    t.shot("gui-06-files-etc")
    etc_img = t.img("gui-06-files-etc")
    expect(region_hash(etc_img, *list_box) != region_hash(root_img, *list_box),
           "files: clicking sidebar System listed /etc")
    expect(region_hash(etc_img, *status_box) !=
           region_hash(root_img, *status_box),
           "files: status bar updated to the new directory item count")

    # Select /etc/cheater-release: parent slot 0, file slot 1 (col 1, row 0).
    t.click_at(619, 226)
    t.park()
    t.shot("gui-07-files-selected")
    sel_img = t.img("gui-07-files-selected")
    expect(region_hash(sel_img, *status_box) !=
           region_hash(etc_img, *status_box),
           "files: selecting cheater-release shows its byte size in the status bar")

    # Toolbar back chevron returns to root.
    t.click_at(466, 138)
    t.park()
    root2 = t.grab("gui-files-root-again")
    expect(region_hash(root2, *list_box) == region_hash(root_img, *list_box) and
           region_hash(root2, *status_box) == region_hash(root_img, *status_box),
           "files: toolbar back button returned to the root listing")

    # 4. Drag the Files window by its title bar: (260,78) -> (460,188).
    t.move_to(650, 95)
    t.mon.cmd("mouse_button 1")
    time.sleep(0.15)
    t.move_to(760, 150, 0.08)
    t.move_to(850, 205, 0.12)
    t.mon.cmd("mouse_button 0")
    time.sleep(0.35)
    t.park()
    t.shot("gui-08-window-dragged")
    drag_img = t.img("gui-08-window-dragged")
    expect(pixel(drag_img, 477, 205) == FOCUS_RED,
           "window: title-bar drag moved Files to (460,188)")
    expect(pixel(drag_img, 277, 95) != FOCUS_RED,
           "window: old Files title bar position was vacated")

    # 5. Focus Terminal from the dock, minimize via yellow, restore via dock.
    t.click_at(607, 762)
    t.park()
    t.shot("gui-10-terminal-focused")
    focus_img = t.img("gui-10-terminal-focused")
    expect(pixel(focus_img, 597, 365) == FOCUS_RED and
           pixel(focus_img, 900, 365) == TITLE_DARK,
           "dock: Terminal icon raised and focused the Terminal window")
    t.click_at(626, 365)
    t.park()
    t.shot("gui-09-terminal-minimized")
    min_img = t.img("gui-09-terminal-minimized")
    expect(pixel(min_img, 900, 365) != TITLE_DARK,
           "window: yellow button minimized Terminal")
    expect(pixel(min_img, 597, 365) != FOCUS_RED,
           "window: minimized Terminal no longer draws focused lights")
    t.click_at(607, 762)
    t.park()
    t.shot("gui-10-terminal-restored")
    restored_img = t.img("gui-10-terminal-restored")
    expect(pixel(restored_img, 597, 365) == FOCUS_RED and
           pixel(restored_img, 900, 365) == TITLE_DARK,
           "window: dock click restored and focused Terminal")

    # 6. Maximize/restore via green button (screen 650,365 -> 78,47).
    t.click_at(650, 365)
    t.park()
    t.shot("gui-11-terminal-maximized")
    max_img = t.img("gui-11-terminal-maximized")
    expect(pixel(max_img, 25, 47) == FOCUS_RED,
           "window: green button maximized Terminal; close light fill at (25,47)")
    expect(pixel(max_img, 900, 45) == (47, 49, 53) and
           pixel(max_img, 1240, 45) == (47, 49, 53),
           "window: maximized Terminal title bar spans the desktop")
    t.click_at(78, 47)  # green button inside the maximized frame
    t.park()
    t.shot("gui-12-terminal-restored-size")
    size_img = t.img("gui-12-terminal-restored-size")
    expect(pixel(size_img, 597, 365) == FOCUS_RED and
           pixel(size_img, 900, 365) == TITLE_DARK,
           "window: green button restored the original Terminal bounds")
    expect(pixel(size_img, 1240, 45) != (47, 49, 53),
           "window: restored Terminal no longer covers the top-right desktop")

    # 7. Welcome window button "About Cheater OS" (screen 336,459).
    t.click_at(336, 459)
    t.park()
    t.shot("gui-17-welcome-about")
    welcome_about = t.img("gui-17-welcome-about")
    expect(pixel(welcome_about, 377, 185) == FOCUS_RED,
           "welcome: About Cheater OS button opened the focused About window")
    t.click_at(382, 185)  # close About via its red light
    t.park()
    t.shot("gui-about-closed")
    expect(pixel(t.img("gui-about-closed"), 377, 185) != FOCUS_RED,
           "window: red button closed the About window")

    # 8. Settings: home, appearance switches, icon toggle, wallpaper picker.
    t.click_at(661, 762)
    t.park()
    t.shot("gui-13-settings")
    set_img = t.img("gui-13-settings")
    expect(pixel(set_img, 277, 105) == FOCUS_RED,
           "dock: Settings icon opened the focused Settings window")
    expect(pixel(set_img, 980, 640) == SETTINGS_BG,
           "settings: light PureDarwin background at (980,640)")

    wallpaper_box = (60, 520, 240, 700)  # free desktop area left of Settings
    before_dim = region_avg(set_img, *wallpaper_box)
    t.click_at(600, 464)  # row 0: Dim picture
    t.park()
    t.shot("gui-14-settings-dim")
    dim_img = t.img("gui-14-settings-dim")
    after_dim = region_avg(dim_img, *wallpaper_box)
    expect(after_dim < before_dim * 0.90,
           f"settings: Dim picture darkened the wallpaper ({before_dim:.1f} -> {after_dim:.1f})")

    topbar_box = (1204, 2, 1278, 24)
    before_clock = region_hash(dim_img, *topbar_box)
    t.click_at(600, 556)  # row 2: 24-hour clock
    t.park()
    t.shot("gui-15-settings-12h")
    clock_img = t.img("gui-15-settings-12h")
    expect(region_hash(clock_img, *topbar_box) != before_clock,
           "settings: 24-hour clock toggle reformatted the menu-bar clock")

    icons_box = (1170, 30, 1270, 342)
    title_box = (0, 0, 400, 26)  # logo + "Velocity / Settings", no clock
    icons_on = region_hash(clock_img, *icons_box)
    title_on = region_hash(clock_img, *title_box)
    t.click_at(600, 510)  # row 1: Desktop icons off
    t.park()
    t.shot("gui-16-settings-icons-off")
    off_img = t.img("gui-16-settings-icons-off")
    expect(region_hash(off_img, *icons_box) != icons_on,
           "settings: Desktop icons toggle removed the right-hand icon column")
    expect(region_hash(off_img, *title_box) == title_on,
           "settings: menu-bar branding is unaffected by toggling desktop icons")
    t.click_at(600, 510)  # row 1: Desktop icons back on
    t.park()
    back_img = t.grab("gui-icons-back")
    expect(region_hash(back_img, *icons_box) == icons_on,
           "settings: Desktop icons toggle re-enabled the shortcuts exactly")

    # Home tile 1 "Desktop" opens the wallpaper pane; select Lagoon swatch.
    t.click_at(548, 371)
    t.park()
    t.shot("gui-16b-settings-wallpaper-pane")
    wpane = t.img("gui-16b-settings-wallpaper-pane")
    expect(region_hash(wpane, 300, 165, 980, 270) !=
           region_hash(clock_img, 300, 165, 980, 270),
           "settings: Desktop tile opened the wallpaper pane")
    t.click_at(548, 310)  # Lagoon swatch
    t.park()
    t.shot("gui-17-wallpaper-lagoon")
    lagoon_img = t.img("gui-17-wallpaper-lagoon")
    expect(pixel(lagoon_img, 548, 275) == ORANGE,
           "settings: selected Lagoon swatch carries the orange ring")
    expect(region_hash(lagoon_img, *wallpaper_box) !=
           region_hash(wpane, *wallpaper_box),
           "settings: selecting Lagoon repainted the desktop wallpaper")
    t.click_at(356, 141)  # back chevron -> home
    t.park()
    home_again = t.grab("gui-settings-home-again")
    expect(region_hash(home_again, 300, 165, 980, 270) !=
           region_hash(wpane, 300, 165, 980, 270),
           "settings: back chevron returned to the home banner")

    # 9. Desktop icon "Cheater OS" opens About.
    t.click_at(1240, 288)
    t.park()
    t.shot("gui-18-about-from-desktop")
    desktop_about = t.img("gui-18-about-from-desktop")
    expect(pixel(desktop_about, 377, 185) == FOCUS_RED,
           "desktop: Cheater OS icon opened the focused About window")
    t.click_at(382, 185)  # close About
    t.park()
    closed_img = t.grab("gui-about-closed-2")
    expect(pixel(closed_img, 377, 185) != FOCUS_RED,
           "window: red button closed the desktop-opened About window")

    # 10. Dock About icon hover tooltip and click.
    t.move_to(726, 762)
    t.shot("gui-19-dock-about-hover")
    expect(region_hash(t.img("gui-19-dock-about-hover"), 689, 696, 766, 733) !=
           region_hash(closed_img, 689, 696, 766, 733),
           "dock: hovering About draws its tooltip")
    t.click()
    t.park()
    t.shot("gui-20-about-from-dock")
    dock_about = t.img("gui-20-about-from-dock")
    expect(pixel(dock_about, 377, 185) == FOCUS_RED,
           "dock: About icon opened the focused About window")

    # 11. Terminal command 'clear' / 'exit' integration on the real desktop.
    t.click_at(607, 762)  # Terminal dock icon focuses Terminal
    t.park()
    t.enter("clear")
    t.enter("exit")
    t.park()
    t.shot("gui-21-terminal-exit")
    ex_img = t.img("gui-21-terminal-exit")
    expect(pixel(ex_img, 900, 365) != TITLE_DARK,
           "terminal: 'clear' + 'exit' closed the Terminal window")
    expect(pixel(ex_img, 377, 185) == FOCUS_RED,
           "window: closing Terminal returned focus to the About window")
    serial = t.serial_text()
    for bad in ("Kernel panic", "panic(cpu", "Failed to send exception",
                "velocityd: /dev/fb0", "velocityd: Failed", "velocityd: failed"):
        if bad in serial:
            raise Failure(f"serial log contains failure marker: {bad}")
    expect(True, "serial: no kernel panic and no velocityd errors")


def main() -> int:
    t = GuiTest()
    try:
        t.start()
        run(t)
        print()
        print(f"GUI smoke test passed: {len(t.shots)} screenshots in build/logs/")
        return 0
    except Failure as exc:
        print(f"\nFAIL: {exc}")
        tail = t.serial_text()[-1500:]
        if tail:
            print("--- serial tail ---")
            print(tail)
        return 1
    finally:
        t.stop()


if __name__ == "__main__":
    sys.exit(main())
