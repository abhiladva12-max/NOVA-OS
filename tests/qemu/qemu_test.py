#!/usr/bin/env python3
"""Boot the ISO in headless QEMU and drive it with virtual keyboard and mouse.

Results are judged from the kernel's serial log. Input is injected through
QEMU's QMP socket, so it passes through the emulated PS/2 hardware and the
kernel's real interrupt handlers.
"""
import json
import os
import re
import socket
import subprocess
import sys
import time

ISO = "build/newos.iso"
LOG = "build/qemu-serial.log"
SOCK = "build/qmp.sock"
SHOT = "build/qemu-desktop.ppm"


class Failure(Exception):
    pass


class Machine:
    def __init__(self):
        for path in (LOG, SOCK, SHOT):
            if os.path.exists(path):
                os.remove(path)
        self.proc = subprocess.Popen([
            "qemu-system-x86_64", "-cdrom", ISO, "-boot", "d", "-m", "512M",
            "-vga", "std", "-display", "none", "-no-reboot",
            "-serial", "file:" + LOG,
            "-qmp", "unix:%s,server=on,wait=off" % SOCK])
        self.qmp = None
        self.x = self.y = 0
        self.seen = 0  # how much of the log earlier waits have consumed

    def log(self):
        try:
            with open(LOG, errors="replace") as f:
                return f.read()
        except FileNotFoundError:
            return ""

    def wait(self, text, timeout=20):
        """Wait for text to appear after the previously matched line."""
        end = time.time() + timeout
        while time.time() < end:
            log = self.log()
            if "PANIC" in log:
                raise Failure("kernel panic")
            at = log.find(text, self.seen)
            if at >= 0:
                self.seen = at + len(text)
                return
            if self.proc.poll() is not None:
                raise Failure("QEMU exited while waiting for: " + text)
            time.sleep(0.1)
        raise Failure("timed out waiting for: " + text)

    def connect(self):
        end = time.time() + 10
        while not os.path.exists(SOCK):
            if time.time() > end:
                raise Failure("QMP socket was not created")
            time.sleep(0.1)
        s = socket.socket(socket.AF_UNIX)
        s.connect(SOCK)
        self.qmp = s.makefile("rw")
        self.qmp.readline()  # greeting
        self.command("qmp_capabilities")

    def command(self, name, **arguments):
        self.qmp.write(json.dumps({"execute": name,
                                   "arguments": arguments}) + "\n")
        self.qmp.flush()
        while True:
            line = self.qmp.readline()
            if not line:
                raise Failure("QEMU closed the QMP connection")
            reply = json.loads(line)
            if "error" in reply:
                raise Failure("QMP: %s" % reply["error"])
            if "return" in reply:
                return reply["return"]

    # keyboard
    def key(self, code, down):
        self.command("input-send-event", events=[{"type": "key", "data": {
            "down": down, "key": {"type": "qcode", "data": code}}}])
        time.sleep(0.03)

    def tap(self, *codes):
        for c in codes:
            self.key(c, True)
        for c in reversed(codes):
            self.key(c, False)

    def type(self, text):
        for ch in text:
            self.tap({" ": "spc", "\n": "ret"}.get(ch, ch))

    # mouse (relative PS/2 movement in small steps)
    def rel(self, dx, dy):
        self.command("input-send-event", events=[
            {"type": "rel", "data": {"axis": "x", "value": dx}},
            {"type": "rel", "data": {"axis": "y", "value": dy}}])
        time.sleep(0.02)

    def home(self):
        for _ in range(100):
            self.rel(-20, -20)
        self.x = self.y = 0
        time.sleep(0.5)

    def move(self, x, y):
        while (self.x, self.y) != (x, y):
            dx = max(-10, min(10, x - self.x))
            dy = max(-10, min(10, y - self.y))
            self.rel(dx, dy)
            self.x += dx
            self.y += dy
        time.sleep(0.3)

    def button(self, down):
        self.command("input-send-event", events=[
            {"type": "btn", "data": {"down": down, "button": "left"}}])
        time.sleep(0.15)

    def click(self, x, y):
        self.move(x, y)
        self.button(True)
        self.button(False)

    def drag(self, x0, y0, x1, y1):
        self.move(x0, y0)
        self.button(True)
        self.move(x1, y1)
        self.button(False)


def step(name):
    print("  " + name, flush=True)


def run(m):
    step("boot reaches the desktop")
    m.wait("[boot] desktop ready", timeout=120)
    log = m.log()
    for test in ("exception", "pmm", "heap", "paging", "timer-irq"):
        step("kernel self-test: " + test)
        if "[selftest] %s: PASS" % test not in log:
            raise Failure("self-test did not pass: " + test)
    size = re.search(r"framebuffer (\d+)x(\d+)x", log)
    width, height = int(size.group(1)), int(size.group(2))
    m.connect()
    time.sleep(1)

    step("keyboard: Ctrl+Esc opens the start menu")
    m.tap("ctrl", "esc")
    m.wait("[desktop] start menu open")

    step("keyboard: search and launch the Terminal")
    m.type("term\n")
    m.wait("[wm] open Terminal at 120,60 size 660x420")

    step("keyboard: run a shell command")
    m.type("ver\n")
    m.wait("[terminal] command: ver")

    step("mouse: move the window by its title bar")
    m.home()
    m.drag(320, 74, 420, 124)
    m.wait("[wm] moved Terminal to 220,110")

    step("mouse: resize from the bottom-right corner")
    m.drag(877, 527, 917, 557)
    m.wait("[wm] resized Terminal to 700x450")

    step("mouse: minimise button")
    m.click(220 + 700 - 3 * 34 + 17, 124)
    m.wait("[wm] minimize Terminal")

    step("mouse: restore from the taskbar")
    m.click(60 + 75, height - 20)
    m.wait("[wm] restore Terminal")

    step("mouse: maximise and restore")
    m.click(220 + 700 - 2 * 34 + 17, 124)
    m.wait("[wm] maximize Terminal")
    m.click(width - 2 * 34 + 17, 14)
    m.wait("[wm] restore Terminal")

    step("screenshot")
    m.command("screendump", filename=os.path.abspath(SHOT))

    step("mouse: close button")
    m.click(220 + 700 - 34 + 17, 124)
    m.wait("[wm] close Terminal")

    step("shut down from a new terminal")
    m.tap("ctrl", "esc")
    m.wait("[desktop] start menu open")
    m.type("term\n")
    m.wait("[wm] open Terminal")
    m.type("shutdown\n")
    m.wait("[terminal] command: shutdown")
    time.sleep(0.5)
    try:
        m.tap("ret")  # confirm the dialog; QEMU may quit mid-keystroke
    except (Failure, OSError, ValueError):
        pass
    try:
        m.proc.wait(timeout=20)
    except subprocess.TimeoutExpired:
        raise Failure("the machine did not power off")
    if "[power] shutting down" not in m.log():
        raise Failure("no shutdown message in the log")


def main():
    if not os.path.exists(ISO):
        print("FAIL: %s not found; run ./build.sh" % ISO)
        return 1
    m = Machine()
    try:
        run(m)
    except (Failure, OSError) as error:
        print("FAIL:", error)
        print("---- last serial output ----")
        print("\n".join(m.log().splitlines()[-30:]))
        return 1
    finally:
        if m.proc.poll() is None:
            m.proc.kill()
    print("QEMU boot and input test: PASS (screenshot: %s)" % SHOT)
    return 0


if __name__ == "__main__":
    sys.exit(main())
