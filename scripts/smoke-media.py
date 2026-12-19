#!/usr/bin/env python3
"""Boot generated media read-only under QEMU; test real GOP pixels and input."""
import argparse
import json
from pathlib import Path
import shutil
import socket
import subprocess
import tempfile
import time


class QMP:
    def __init__(self, address):
        self.socket = socket.socket(socket.AF_UNIX)
        self.socket.settimeout(3)
        self.socket.connect(str(address))
        self.stream = self.socket.makefile('rwb')
        json.loads(self.stream.readline())
        self.command('qmp_capabilities')

    def command(self, command, arguments=None):
        self.stream.write((json.dumps({'execute': command, 'arguments': arguments or {}})+'\n').encode())
        self.stream.flush()
        while True:
            line = self.stream.readline()
            if not line:
                raise RuntimeError('QMP disconnected')
            reply = json.loads(line)
            if 'error' in reply:
                raise RuntimeError(reply['error'])
            if 'return' in reply:
                return reply['return']

    def close(self):
        self.stream.close()
        self.socket.close()


def ovmf():
    for root in (Path('/usr/share/OVMF'), Path('/usr/share/edk2/ovmf')):
        for suffix in ('_4M', ''):
            code, variables = (root/f'OVMF_{kind}{suffix}.fd' for kind in ('CODE', 'VARS'))
            if code.is_file() and variables.is_file():
                return code, variables
    raise RuntimeError('OVMF non-Secure-Boot firmware pair not found')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('media', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--mode', choices=['velocity', 'xnu'], required=True)
    args = parser.parse_args()
    media = args.media.resolve(strict=True)
    formats = {'.img': 'raw', '.vdi': 'vdi'}
    if media.suffix not in ('.iso', *formats):
        parser.error('media must be an ISO, raw IMG or VirtualBox VDI')
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    stem = media.name.replace('.', '-')
    log = output/(stem+'.serial.log')
    code, template = ovmf()
    with tempfile.TemporaryDirectory(prefix='cheater-qemu-') as tmp:
        base = Path(tmp)
        variables = base/'vars.fd'
        shutil.copyfile(template, variables)
        path = base/'qmp.sock'
        disk = ['-cdrom', str(media), '-boot', 'order=d'] if media.suffix == '.iso' else [
            '-drive', f'file={media},format={formats[media.suffix]},snapshot=on', '-boot', 'order=c']
        cmd = ['qemu-system-x86_64', '-machine', 'q35', '-accel', 'tcg', '-cpu', 'Haswell',
               '-smp', '2', '-m', '2048', '-nic', 'none', '-display', 'none', '-vga', 'std',
               '-no-reboot', '-serial', f'file:{log}', '-qmp', f'unix:{path},server=on,wait=off',
               '-drive', f'if=pflash,format=raw,readonly=on,file={code}',
               '-drive', f'if=pflash,format=raw,file={variables}', *disk]
        with (output/(stem+'.qemu.log')).open('w') as err:
            proc = subprocess.Popen(cmd, stdout=err, stderr=err)
            qmp = None
            try:
                deadline = time.monotonic()+20
                while not path.exists():
                    if proc.poll() is not None or time.monotonic() > deadline:
                        raise RuntimeError('QEMU did not start; inspect QEMU log')
                    time.sleep(.2)
                qmp = QMP(path)
                if args.mode == 'velocity':
                    from PIL import Image
                    screenshot = base/'screen.ppm'
                    def wait_for_theme(light, filename):
                        end = time.monotonic()+75
                        while time.monotonic() < end and proc.poll() is None:
                            qmp.command('screendump', {'filename': str(screenshot)})
                            with Image.open(screenshot) as im:
                                if im.width >= 640 and im.height >= 480:
                                    # A blank screen or firmware splash must not pass.
                                    margin = 40 if im.width >= 900 else 16
                                    rail = 218 if im.width >= 900 else 158
                                    panel = (247,249,252) if light else (21,31,42)
                                    if (im.getpixel((10,10)) == (16,25,35)
                                            and im.getpixel((30,15)) == (246,170,115)
                                            and im.getpixel((margin+rail+10,110)) == panel):
                                        im.save(output/filename)
                                        return
                            time.sleep(1)
                        if screenshot.exists():
                            with Image.open(screenshot) as im:
                                im.save(output/(stem+'-last.png'))
                        if log.exists():
                            print(log.read_bytes().decode(errors='replace')[-8000:])
                        raise RuntimeError('Velocity expected screen did not appear; inspect last screenshot and serial log')
                    wait_for_theme(False, stem+'-dark.png')
                    qmp.command('human-monitor-command', {'command-line': 'sendkey t'})
                    wait_for_theme(True, stem+'-light.png')
                    print(f'PASS {media.name}: GUI rendered and T theme input worked')
                else:
                    # Require evidence of actual XNU startup and PID 1, not
                    # merely firmware graphics, loader output, or a timeout.
                    end = time.monotonic()+180
                    serial = ''
                    reached = False
                    while proc.poll() is None and time.monotonic() < end:
                        serial = log.read_bytes().decode(errors='replace') if log.exists() else ''
                        if 'panic(cpu' in serial.lower():
                            break
                        if ('Darwin Kernel Version' in serial and
                                'CHEATER_PID1_READY' in serial and 'cheater:/$' in serial):
                            reached = True
                            break
                        time.sleep(1)
                    if proc.poll() is None:
                        qmp.command('screendump', {'filename': str(output/(stem+'.ppm'))})
                    serial = log.read_bytes().decode(errors='replace') if log.exists() else serial
                    status = ('PASS: XNU kernel and PID 1 rescue prompt reached.\n' if reached else
                              'FAIL: XNU PID 1 rescue prompt not verified.\n')
                    (output/(stem+'.status.txt')).write_text(status)
                    print(serial[-8000:])
                    print(status)
                    if not reached:
                        raise RuntimeError(status.strip())
            finally:
                if qmp:
                    qmp.close()
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait()


if __name__ == '__main__':
    main()
