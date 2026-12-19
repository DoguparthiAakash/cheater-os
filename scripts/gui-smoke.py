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

TITLEBAR_FOCUSED = (37, 42, 54)  # 0x252A36
CURSOR_PIXEL = (250, 248, 244)   # 0xFAF8F4 arrow fill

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
    # 1. Startup desktop: Welcome + focused Terminal.
    t.park()
    t.shot("gui-01-startup")
    startup = t.img("gui-01-startup")
    expect(pixel(startup, 800, 101) == TITLEBAR_FOCUSED,
           "startup: focused Terminal title bar drawn at (800,101)")
    expect(pixel(startup, 900, 690) != (0, 0, 0),
           "startup: wallpaper frame presented to /dev/fb0")

    # 2. Terminal: help output, then real VFS commands and error handling.
    t.enter("help")
    t.shot("gui-02-terminal-help")
    expect(region_hash(t.img("gui-02-terminal-help"), 692, 140, 1238, 468) !=
           region_hash(startup, 692, 140, 1238, 468),
           "terminal: 'help' painted output into the window")

    for cmd in ("ls /", "cat /etc/cheater-release", "cheaterfetch",
                "date", "echo hello velocity", "boguscmd"):
        t.enter(cmd)
    t.shot("gui-03-terminal-output")
    expect(region_hash(t.img("gui-03-terminal-output"), 692, 140, 1238, 468) !=
           region_hash(t.img("gui-02-terminal-help"), 692, 140, 1238, 468),
           "terminal: ls/cat/cheaterfetch/echo/error output updated the screen")

    # 3. Dock hover tooltip + Files app.
    t.move_to(611, 750)
    t.shot("gui-04-dock-hover-files")
    expect(region_hash(t.img("gui-04-dock-hover-files"), 560, 676, 664, 714) !=
           region_hash(startup, 560, 676, 664, 714),
           "dock: hovering the Files icon draws its tooltip")

    t.click()
    t.park()
    t.shot("gui-05-files-root")
    root_img = t.img("gui-05-files-root")
    expect(root_img[2] != startup[2], "dock: clicking Files opened the Files window")
    # Files window is centred at (350,170,580,400); list region.
    list_box = (512, 250, 918, 530)
    expect(region_hash(root_img, *list_box) !=
           region_hash(startup, *list_box),
           "files: root directory entries are drawn in the list")

    # Sidebar "System" (/etc) row at screen (360..492, 258..290).
    t.click_at(426, 274)
    t.park()
    t.shot("gui-06-files-etc")
    etc_img = t.img("gui-06-files-etc")
    expect(region_hash(etc_img, *list_box) != region_hash(root_img, *list_box),
           "files: clicking sidebar System listed /etc")
    status_box = (362, 536, 920, 566)
    expect(region_hash(etc_img, *status_box) !=
           region_hash(root_img, *status_box),
           "files: status bar updated to the new directory item count")

    # Select /etc/cheater-release: parent row 0, file row 1 => screen y ~291.
    t.click_at(650, 291)
    t.park()
    t.shot("gui-07-files-selected")
    sel_img = t.img("gui-07-files-selected")
    expect(region_hash(sel_img, *status_box) != region_hash(etc_img, *status_box),
           "files: selecting cheater-release shows its byte size in the status bar")

    # Back to root via the ".." row (row 0 at screen y ~263).
    t.click_at(650, 263)
    t.park()

    # 4. Drag the Files window by its title bar: (350,170) -> (630,320).
    t.move_to(640, 190)
    t.mon.cmd("mouse_button 1")
    time.sleep(0.15)
    t.move_to(760, 250, 0.08)
    t.move_to(920, 340, 0.12)
    t.mon.cmd("mouse_button 0")
    time.sleep(0.35)
    t.park()
    t.shot("gui-08-window-dragged")
    drag_img = t.img("gui-08-window-dragged")
    expect(pixel(drag_img, 800, 330) == TITLEBAR_FOCUSED,
           "window: title-bar drag moved Files to (630,320)")
    expect(pixel(drag_img, 400, 185) != TITLEBAR_FOCUSED,
           "window: Files title bar no longer occupies its old position")

    # 5. Minimize Terminal via yellow button (local 46,20 -> screen 730,116).
    t.click_at(730, 116)
    t.park()
    t.shot("gui-09-terminal-minimized")
    min_img = t.img("gui-09-terminal-minimized")
    expect(pixel(min_img, 800, 101) != TITLEBAR_FOCUSED,
           "window: yellow button minimized Terminal")
    # Restore from the Terminal dock icon.
    t.click_at(553, 750)
    t.park()
    expect(True, "dock: Terminal icon click returned (window restored)")
    t.shot("gui-10-terminal-restored")
    restored_img = t.img("gui-10-terminal-restored")
    expect(pixel(restored_img, 800, 101) == TITLEBAR_FOCUSED,
           "window: dock click restored and focused Terminal")

    # 6. Maximize/restore via green button (local 70,20 -> screen 754,116).
    t.click_at(754, 116)
    t.park()
    t.shot("gui-11-terminal-maximized")
    max_img = t.img("gui-11-terminal-maximized")
    expect(pixel(max_img, 1200, 60) == TITLEBAR_FOCUSED,
           "window: green button maximized Terminal across the screen")
    expect(pixel(max_img, 620, 60) == TITLEBAR_FOCUSED,
           "window: maximized Terminal title bar covers desktop outside its old bounds")
    t.click_at(78, 56)  # green button inside the maximized frame
    t.park()
    t.shot("gui-12-terminal-restored-size")
    size_img = t.img("gui-12-terminal-restored-size")
    expect(pixel(size_img, 1200, 60) != TITLEBAR_FOCUSED and
           pixel(size_img, 800, 101) == TITLEBAR_FOCUSED,
           "window: green button restored the original Terminal bounds")

    # 7. Settings: appearance toggles from the dock icon (669,750).
    t.click_at(669, 750)
    t.park()
    t.shot("gui-13-settings")
    set_img = t.img("gui-13-settings")
    expect(pixel(set_img, 850, 240) == (23, 26, 33),
           "dock: Settings window opened at its centred bounds")

    wallpaper_box = (100, 560, 600, 700)  # free desktop area below Welcome
    before_dim = region_avg(set_img, *wallpaper_box)
    t.click_at(600, 299)  # row 0: Dim wallpaper
    t.park()
    t.shot("gui-14-settings-dim")
    dim_img = t.img("gui-14-settings-dim")
    after_dim = region_avg(dim_img, *wallpaper_box)
    expect(after_dim < before_dim * 0.90,
           f"settings: Dim wallpaper darkened the desktop ({before_dim:.1f} -> {after_dim:.1f})")

    topbar_box = (1040, 4, 1270, 28)
    before_clock = region_hash(dim_img, *topbar_box)
    t.click_at(600, 427)  # row 2: 24-hour clock
    t.park()
    t.shot("gui-15-settings-12h")
    clock_img = t.img("gui-15-settings-12h")
    expect(region_hash(clock_img, *topbar_box) != before_clock,
           "settings: 24-hour clock toggle reformatted the top-bar clock")

    icons_box = (20, 60, 94, 330)
    icons_on = region_hash(clock_img, *icons_box)
    t.click_at(600, 363)  # row 1: Desktop icons off
    t.park()
    t.shot("gui-16-settings-icons-off")
    icons_off = t.img("gui-16-settings-icons-off")
    expect(region_hash(icons_off, *icons_box) != icons_on,
           "settings: Desktop icons toggle removed the desktop shortcuts")
    title_box = (0, 0, 400, 32)  # logo + "Velocity / Settings", no clock
    expect(region_hash(icons_off, *title_box) ==
           region_hash(clock_img, *title_box),
           "settings: top-bar branding is unaffected by toggling desktop icons")
    t.click_at(600, 363)  # row 1: Desktop icons back on
    t.park()
    back_img = t.grab("gui-icons-back")
    expect(region_hash(back_img, *icons_box) == icons_on,
           "settings: Desktop icons toggle re-enabled the shortcuts exactly")

    # 8. Desktop icon "Cheater OS" opens About (click at 50,280).
    t.click_at(50, 280)
    t.park()
    t.shot("gui-17-about")
    about_img = t.img("gui-17-about")
    expect(pixel(about_img, 850, 148) == TITLEBAR_FOCUSED,
           "desktop: Cheater OS icon opened the focused About window")

    # Close About via red button (About at 390,144; local 22,20).
    t.click_at(412, 164)
    t.park()
    closed_img = t.grab("gui-about-closed")
    expect(pixel(closed_img, 850, 148) != TITLEBAR_FOCUSED,
           "window: red button closed the About window")

    # 9. Welcome window button "About Cheater OS" (screen 384,464).
    t.click_at(384, 464)
    t.park()
    t.shot("gui-18-about-from-welcome")
    expect(pixel(t.img("gui-18-about-from-welcome"), 850, 148) == TITLEBAR_FOCUSED,
           "welcome: About Cheater OS button opened About")
    t.click_at(412, 164)  # close it again
    t.park()

    # 10. Remaining dock icon: About, then hover tooltip for About.
    t.move_to(727, 750)
    t.shot("gui-19-dock-about-hover")
    expect(region_hash(t.img("gui-19-dock-about-hover"), 680, 676, 776, 714) !=
           region_hash(t.img("gui-18-about-from-welcome"), 680, 676, 776, 714),
           "dock: hovering About draws its tooltip")
    t.click()
    t.park()
    t.shot("gui-20-about-from-dock")
    expect(pixel(t.img("gui-20-about-from-dock"), 850, 148) == TITLEBAR_FOCUSED,
           "dock: About icon opened the About window")

    # 11. Terminal command 'open' / 'exit' integration on the real desktop.
    # Restore Terminal from the dock, focus it, and run 'clear' + 'exit'.
    t.click_at(553, 750)  # Terminal dock icon focuses Terminal
    t.park()
    t.enter("clear")
    t.enter("exit")
    t.park()
    t.shot("gui-21-terminal-exit")
    ex_img = t.img("gui-21-terminal-exit")
    expect(pixel(ex_img, 800, 101) != TITLEBAR_FOCUSED,
           "terminal: 'clear' + 'exit' closed the Terminal window")
    expect(pixel(ex_img, 850, 148) == TITLEBAR_FOCUSED,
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
