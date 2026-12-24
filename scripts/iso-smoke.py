#!/usr/bin/env python3
"""Boot the Cheater OS ISO in QEMU/OVMF and verify the Velocity desktop.

Boots build/image/cheater-os.iso from an emulated optical drive (not the raw
ESP disk image) with a fresh OVMF variable store, waits for the serial
markers from cheater-init/velocityd, captures a screendump of the framebuffer
and checks that the desktop actually rendered.

Evidence:
  build/logs/qemu-iso-serial.log
  build/logs/iso-smoke-desktop.png

Run with: make iso && python3 scripts/iso-smoke.py
This verifies the EFI image in QEMU/OVMF; VirtualBox itself is not driven here.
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
ISO = os.path.join(ROOT, "build", "image", "cheater-os.iso")
VARS_RUN = "/tmp/cheater-iso-vars.fd"
SERIAL = os.path.join(LOGS, "qemu-iso-serial.log")
MON_SOCK = "/tmp/cheater-iso-mon.sock"
STDERR = os.path.join(LOGS, "qemu-iso-stderr.log")
SHOT_PNG = os.path.join(LOGS, "iso-smoke-desktop.png")
SHOT_PPM = "/tmp/cheater-iso-desktop.ppm"

MARKERS = (
    "BSD root: md0",
    "cheaterfb: /dev/fb0 1280x800 stride 5120 depth 32",
    "cheaterinput: /dev/input0 PS/2 ready",
    "cheater-init: starting /usr/bin/velocityd",
    "velocityd: Velocity desktop ready (1280x800 XRGB",
    "cheater-init: starting /bin/csh-cheater",
)
BAD_MARKERS = ("Kernel panic", "panic(cpu", "Failed to send exception",
               "velocityd: /dev/fb0", "velocityd: Failed", "velocityd: failed")


class Failure(Exception):
    pass


def qemu_share() -> str:
    for p in ("/usr/local/share/qemu", "/opt/homebrew/share/qemu"):
        if os.path.isfile(os.path.join(p, "edk2-x86_64-code.fd")):
            return p
    raise Failure("edk2-x86_64-code.fd not found; install QEMU with EDK2 firmware")


def monitor_cmd(sock: socket.socket, line: str, timeout: float = 5.0) -> str:
    sock.sendall((line + "\n").encode())
    buf = b""
    end = time.time() + timeout
    while b"(qemu) " not in buf:
        if time.time() > end:
            raise Failure(f"monitor timeout after {line!r}")
        try:
            chunk = sock.recv(65536)
        except socket.timeout:
            continue
        if not chunk:
            raise Failure(f"monitor connection closed after {line!r}")
        buf += chunk
    return buf.decode("utf-8", "replace")


def load_ppm(path: str):
    data = open(path, "rb").read()
    parts = data.split(b"\n", 3)
    if len(parts) != 4 or parts[0] != b"P6" or parts[2] != b"255":
        raise Failure(f"{path}: not an 8-bit binary PPM")
    w, h = (int(v) for v in parts[1].split())
    body = parts[3]
    if len(body) != w * h * 3:
        raise Failure(f"{path}: wrong PPM body size")
    return w, h, body


def pixel(img, x: int, y: int):
    w, _, body = img
    i = (y * w + x) * 3
    return body[i], body[i + 1], body[i + 2]


def main() -> int:
    os.makedirs(LOGS, exist_ok=True)
    if not os.path.isfile(ISO):
        print(f"FAIL: {ISO} missing; run make iso first")
        return 1
    for p in (SERIAL, MON_SOCK, SHOT_PPM, SHOT_PNG):
        if os.path.exists(p):
            os.unlink(p)

    share = qemu_share()
    code = os.path.join(share, "edk2-x86_64-code.fd")
    vars_src = os.path.join(share, "edk2-i386-vars.fd")
    if not os.path.isfile(vars_src):
        print(f"FAIL: missing OVMF variable template {vars_src}")
        return 1
    # Always start from a pristine NVRAM: a variable store left over from
    # ESP-disk boots has a saved boot order that no longer points at the DVD.
    shutil.copyfile(vars_src, VARS_RUN)
    qemu = shutil.which("qemu-system-x86_64")
    if not qemu:
        print("FAIL: qemu-system-x86_64 not found")
        return 1

    args = [
        qemu, "-machine", "q35", "-m", "2048", "-smp", "1", "-cpu", "Haswell",
        "-drive", f"if=pflash,format=raw,readonly=on,file={code}",
        "-drive", f"if=pflash,format=raw,file={VARS_RUN}",
        "-cdrom", ISO, "-boot", "d",
        "-display", "none", "-serial", f"file:{SERIAL}",
        "-monitor", f"unix:{MON_SOCK},server,nowait",
        "-net", "none", "-no-reboot",
    ]
    err = open(STDERR, "w")
    p = subprocess.Popen(args, stdout=err, stderr=subprocess.STDOUT)
    sock = None
    rc = 1
    try:
        print(f"Booting {os.path.relpath(ISO, ROOT)} from optical drive...")
        t0 = time.time()
        ready = False
        while time.time() - t0 < 100:
            if os.path.isfile(SERIAL):
                txt = open(SERIAL, "rb").read().decode("utf-8", "replace")
                if "velocityd: Velocity desktop ready" in txt:
                    ready = True
                    break
            if p.poll() is not None:
                break
            time.sleep(0.5)
        if not ready:
            tail = ""
            if os.path.isfile(SERIAL):
                tail = open(SERIAL, "rb").read().decode("utf-8", "replace")[-1500:]
            raise Failure("desktop did not become ready within 100s"
                          + (f"\n--- serial tail ---\n{tail}" if tail else ""))
        print(f"  [ok] ISO booted to Velocity desktop in {time.time() - t0:.1f}s")
        time.sleep(1.2)

        serial = open(SERIAL, "rb").read().decode("utf-8", "replace")
        for m in MARKERS:
            if m not in serial:
                raise Failure(f"missing serial marker: {m}")
            print(f"  [ok] serial marker: {m}")
        for bad in BAD_MARKERS:
            if bad in serial:
                raise Failure(f"serial log contains failure marker: {bad}")
        print("  [ok] serial: no kernel panic / velocityd error")

        # Connect to the QEMU monitor and grab the actual framebuffer.
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(2.0)
        end = time.time() + 5.0
        while True:
            try:
                s.connect(MON_SOCK)
                break
            except OSError:
                if time.time() > end:
                    raise Failure("could not connect to QEMU monitor socket")
                time.sleep(0.1)
        sock = s
        try:
            sock.settimeout(0.1)
            sock.recv(65536)
        except socket.timeout:
            pass
        sock.settimeout(2.0)
        monitor_cmd(sock, f"screendump {SHOT_PPM}")
        img = None
        end = time.time() + 8.0
        while time.time() < end:
            if (os.path.isfile(SHOT_PPM) and
                    os.path.getsize(SHOT_PPM) >= 1280 * 800 * 3):
                try:
                    img = load_ppm(SHOT_PPM)
                    break
                except Failure:
                    pass
            time.sleep(0.02)
        if img is None:
            raise Failure("screendump did not produce a complete 1280x800 frame")
        w, h, body = img
        if (w, h) != (1280, 800):
            raise Failure(f"ISO desktop framebuffer is {w}x{h}, expected 1280x800")
        # Focused Terminal traffic light, its dark titlebar and the Sunset
        # wallpaper corner, the same invariants checked by gui-smoke.py.
        if pixel(img, 597, 365) != (255, 95, 87):
            raise Failure(f"Terminal close light fill at (597,365) is "
                          f"{pixel(img, 597, 365)}, expected red (255, 95, 87)")
        if pixel(img, 900, 365) != (47, 49, 52):
            raise Failure(f"Terminal titlebar pixel at (900,365) is "
                          f"{pixel(img, 900, 365)}, expected (47, 49, 52)")
        if pixel(img, 300, 700) != (240, 181, 131):
            raise Failure(f"Sunset wallpaper pixel at (300,700) is "
                          f"{pixel(img, 300, 700)}, expected (240, 181, 131)")
        if len(set(body[::997])) < 8:
            raise Failure("framebuffer looks blank")
        subprocess.run(["sips", "-s", "format", "png", SHOT_PPM, "--out", SHOT_PNG],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        print(f"  [ok] framebuffer 1280x800 screendump -> build/logs/iso-smoke-desktop.png")
        print("ISO smoke test passed.")
        rc = 0
    except Failure as exc:
        print(f"FAIL: {exc}")
    finally:
        if sock is not None:
            sock.close()
        if p.poll() is None:
            p.terminate()
            try:
                p.wait(timeout=5)
            except Exception:
                p.kill()
        err.close()
        for tmp in (SHOT_PPM, MON_SOCK):
            if os.path.exists(tmp):
                try:
                    os.unlink(tmp)
                except OSError:
                    pass
    return rc


if __name__ == "__main__":
    sys.exit(main())
