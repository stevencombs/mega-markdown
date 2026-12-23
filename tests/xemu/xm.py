"""Xemu test harness for MEGA#Markdown.

Drives xemu-xmega65 on an X display (Xvfb) with xdotool for key presses and
reads memory back through Xemu's uartmon TCP port, so tests check the real
screen RAM instead of guessing from pixels.

Environment:
  MM_ROM      path to a MEGA65 ROM image (never committed; required)
  MM_DISPLAY  X display with a running Xvfb (default :91)
  MM_WORK     scratch dir for the SD image / D81 copies (default /tmp/mm-xemu)
"""
import os, socket, subprocess, time, shutil, re

DISPLAY = os.environ.get("MM_DISPLAY", ":91")
ENV = dict(os.environ, DISPLAY=DISPLAY, SDL_AUDIODRIVER="dummy")
import random


def sh(cmd, **kw):
    return subprocess.run(cmd, shell=True, env=ENV, **kw)


class Xemu:
    def __init__(self, prg, sdimg, d81=None, rom=None, log="/tmp/mm-xemu.log"):
        self.prg, self.sdimg, self.d81 = prg, sdimg, d81
        self.rom = rom or os.environ["MM_ROM"]
        self.log = log
        self.sock = None

    def start(self, wait_ready=True):
        if not os.environ.get("MM_NOKILL"):
            sh("pkill -9 -f xemu-xmega65; sleep 1")
        self.port = random.randint(20000, 40000)
        args = ["xemu-xmega65", "-besure", "-fastboot", "-sdimg", self.sdimg,
                "-rom", self.rom, "-uartmon", ":%d" % self.port]
        if self.prg:  # Xemu injects the PRG and types RUN; None = plain boot
            args += ["-prg", self.prg]
        if self.d81:
            args[1:1] = ["-8", self.d81]
        self.proc = subprocess.Popen(["timeout", "1200"] + args, env=ENV,
                                     stdout=open(self.log, "w"), stderr=subprocess.STDOUT)
        time.sleep(8)
        # dismiss the "no Xemu signature on SD image" pop-ups.
        # The OK button sits near the bottom centre of that dialog.
        for _ in range(4):
            sh("xdotool mousemove 640 575 click 1 >/dev/null 2>&1")
            time.sleep(1)
            sh("xdotool mousemove 640 575 click 1 >/dev/null 2>&1")
            time.sleep(1)
        sh("xdotool search --name 'MEGA65 - Xemu' windowactivate --sync >/dev/null 2>&1")
        sh("xdotool mousemove 640 400 click 1 >/dev/null 2>&1")
        # OpenROM can stop on the hypervisor utility menu. Escape continues to BASIC.
        sh("xdotool key --delay 80 Escape >/dev/null 2>&1")
        time.sleep(1.5)
        sh("xdotool key --delay 80 Escape >/dev/null 2>&1")
        self.connect()
        if wait_ready:
            for _ in range(60):
                if "MEGA#" in self.status() or "HELP" in self.status():
                    break
                time.sleep(1)
        time.sleep(1)

    def connect(self):
        for _ in range(40):
            try:
                self.sock = socket.create_connection(("127.0.0.1", self.port), timeout=2)
                return
            except OSError:
                time.sleep(0.5)
        raise RuntimeError("uartmon not reachable")

    def mon(self, c, settle=0.15):
        self.sock.sendall((c + "\n").encode())
        out = b""
        t0 = time.time()
        self.sock.settimeout(0.4)
        while time.time() - t0 < 5:
            try:
                d = self.sock.recv(65536)
                if not d:
                    break
                out += d
                if out.rstrip().endswith(b"."):
                    break
            except socket.timeout:
                if out:
                    break
        return out.decode(errors="replace")

    def peek(self, addr, n):
        """Read n bytes from a 28-bit address via uartmon 'M' (256 bytes/cmd)."""
        res = bytearray()
        a = addr
        while len(res) < n:
            txt = self.mon("M%X" % a)
            for line in txt.splitlines():
                m = re.match(r":([0-9A-F]+):([0-9A-F]+)", line.strip())
                if m:
                    res += bytes.fromhex(m.group(2))
            a = addr + len(res)
            if not txt:
                break
        return bytes(res[:n])

    def cols(self):
        return 80 if self.peek(0xFFD3031, 1)[0] & 0x80 else 40

    def screen(self):
        c = self.cols()
        raw = self.peek(0x800, c * 25)
        rows = []
        for y in range(25):
            rows.append("".join(chr(b & 0x7F) if 32 <= (b & 0x7F) < 127 else "?" for b in raw[y * c:(y + 1) * c]))
        return rows

    def inverse_cells(self, row):
        c = self.cols()
        raw = self.peek(0x800 + row * c, c)
        return [i for i, b in enumerate(raw) if b & 0x80]

    def status(self):
        try:
            return self.screen()[24]
        except Exception:
            return ""

    def text(self):
        return "\n".join(r.rstrip() for r in self.screen()[:24])

    # ---- input ----------------------------------------------------------
    def key(self, *names, gap=0.12):
        for n in names:
            subprocess.run(["xdotool", "key", "--delay", "60", n], env=ENV)
            time.sleep(gap)

    # Xemu maps the host keyboard by position (C64 layout), so some symbols
    # sit on other host keys: '*' is ']', '+' is keypad plus, ':' is "'",
    # '@' is '['. Shifted digits give the C64 shifted symbols.
    KEYMAP = {" ": "space", "*": "bracketright", "+": "KP_Add", "-": "minus",
              ".": "period", ",": "comma", "/": "slash", ":": "apostrophe",
              ";": "semicolon", "=": "equal", "@": "bracketleft",
              "!": "shift+1", '"': "shift+2", "#": "shift+3", "$": "shift+4",
              "%": "shift+5", "&": "shift+6", "'": "shift+7", "(": "shift+8",
              ")": "shift+9", "?": "shift+slash", "<": "shift+comma",
              ">": "shift+period", "[": "shift+apostrophe", "]": "shift+semicolon",
              "\n": "Return"}

    def keyname(self, ch):
        if ch in self.KEYMAP:
            return self.KEYMAP[ch]
        if ch.isupper():
            return "shift+" + ch.lower()
        return ch

    def type(self, s, delay=55, chunk=12):
        names = [self.keyname(ch) for ch in s]
        for i in range(0, len(names), chunk):
            subprocess.run(["xdotool", "key", "--delay", str(delay)] + names[i:i + chunk], env=ENV)
            time.sleep(0.25)
        time.sleep(0.4)

    def poke(self, addr, data):
        """Write bytes through uartmon 's' (set memory)."""
        self.mon("s%X %s" % (addr, " ".join("%02X" % b for b in data)))

    def regs(self):
        """CPU registers line from uartmon 'r' (PC first)."""
        for line in self.mon("r").splitlines():
            f = line.split()
            if len(f) > 5 and re.match(r"^[0-9A-F]{4}$", f[0]):
                return f
        return []

    def colours(self, row):
        """Colour RAM bytes of one screen row."""
        c = self.cols()
        return self.peek(0xFF80000 + row * c, c)

    def shot(self, path):
        raw = "/tmp/mm-raw%s.png" % DISPLAY.replace(":", "-")   # one per display (parallel runs)
        sh("import -window root %s && convert %s -crop 720x590+280+222 +repage PNG24:%s" % (raw, raw, path))

    def stop(self):
        try:
            self.sock.close()
        except Exception:
            pass
        try:
            self.proc.kill()
            self.proc.wait(5)
        except Exception:
            pass
        # the timeout wrapper does not pass a SIGKILL on: stop this run's
        # Xemu by its uartmon port (other runs keep going, v1.04)
        sh("pkill -f 'uartmon :%d'" % self.port)
        if not os.environ.get("MM_NOKILL"):
            sh("pkill -f xemu-xmega65")
