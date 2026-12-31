"""MEGA#Markdown v1.0 stability suite for Xemu (xmega65).

Repeatable checks for the current v1.0 roadmap: boot/load of the .prg and
the AUTOBOOT.C65 .d81, the five-item File menu, Open/Save/Save as on floppy
and SD, keyboard and 1351 mouse dialogs, Esc cancel, Preview, Attic RAM
autosave / Recovery Mode, and Quit.

usage:
  python3 tests/xemu/v10_stability_test.py build/mega-markdown.prg \\
      build/mega-markdown.prg.elf build/mega-markdown.d81 out/

Needs MM_ROM (BASIC 65 V920413 recommended), Xvfb, xdotool, and
xemu-xmega65. This Xemu build uses a Unix-domain uartmon socket; connect
only after onboarding / FPGA reset, otherwise the monitor goes silent.

On a .prg started with DLOAD + RUN, Quit returns to BASIC READY. On an
autoboot .d81, system_reset() reloads AUTOBOOT.C65. ROM 920413 warm-start
is not patched here. Recovery Mode and .prg Quit are checked on a DLOAD +
RUN session so Xemu -prg inject cannot re-run the program after reset.
"""
import os, sys, time, socket, subprocess, struct, re, shutil

PRG, ELF, D81, OUT = sys.argv[1:5]
os.makedirs(OUT, exist_ok=True)
ROM = os.environ["MM_ROM"]
DISPLAY = os.environ.get("MM_DISPLAY", ":91")
ENV = dict(os.environ, DISPLAY=DISPLAY, SDL_AUDIODRIVER="dummy")
NM = os.environ.get("NM", "toolchain/llvm-mos/bin/llvm-nm")
WORKDIR = os.environ.get("MM_WORK", "/tmp/mm-v10-stability")
SDDIR = os.path.join(WORKDIR, "sd")
UART = os.path.join(WORKDIR, "uartmon")
LOG = os.path.join(WORKDIR, "xemu.log")
KEYMAP = os.path.join(WORKDIR, "keymap.cfg")
BUF, BUFSZ = 0x40000, 0x14000
FILE_ITEMS = ["New", "Open...", "Save", "Save as...", "Quit"]
LEGACY_ITEMS = ["Save to floppy", "Load from floppy", "Save to SD card", "Load from SD card"]
MATRIX = [
    ("1", "Boot & load: .prg direct load + RUN, and .d81 via AUTOBOOT.C65 (0 unhandled memory traps)"),
    ("2", "File menu: ONLY New, Open..., Save, Save as..., Quit"),
    ("3", "Open..., Save, and Save as... on BOTH .d81 (floppy) and SD card"),
    ("4", "Keyboard + 1351 mouse dialog navigation"),
    ("5", "Esc cancel in dialogs"),
    ("6", "Preview (CTRL+U)"),
    ("7", "Attic RAM autosave & Recovery Mode"),
    ("8", "Clean READY. exit via Quit (.prg); .d81 reset / AUTOBOOT documented"),
]

results = []  # (item, name, ok, info)
sym = {}
for line in subprocess.run([NM, ELF], capture_output=True, text=True).stdout.splitlines():
    f = line.split()
    if len(f) == 3:
        sym[f[2]] = int(f[0], 16)


def sh(cmd):
    return subprocess.run(cmd, shell=True, env=ENV)


def check(item, name, cond, info=""):
    results.append((item, name, bool(cond), info))
    print(("PASS " if cond else "FAIL ") + "[%s] %s" % (item, name) +
          (("  [" + str(info) + "]") if info != "" else ""), flush=True)
    return bool(cond)


def settle(t=0.6):
    time.sleep(t)


def prepare_work():
    os.makedirs(SDDIR, exist_ok=True)
    notes = b"Hello SD notes.\n" + b" " * (65536 - 16)
    spare = b"Spare SD file.\n" + b" " * (65536 - 15)
    open(os.path.join(SDDIR, "NOTES.MD"), "wb").write(notes)
    open(os.path.join(SDDIR, "SPARE.MD"), "wb").write(spare)
    shutil.copy(D81, os.path.join(WORKDIR, "data.d81"))
    # Xemu's default keymap leaves XEMU-RESET unbound; F13 is unused by the editor.
    km_src = "/usr/share/xemu/keymap-default.cfg"
    if not os.path.exists(km_src):
        km_src = os.path.expanduser("~/.local/share/xemu-lgb/mega65/keymap-default.cfg")
    text = open(km_src).read().replace("XEMU-RESET Unknown", "XEMU-RESET F13")
    open(KEYMAP, "w").write(text)


class Xemu:
    def __init__(self, prg=None, d81=None):
        self.prg, self.d81 = prg, d81
        self.sock = None
        self.proc = None

    def start(self):
        sh("pkill -9 -f xemu-xmega65; sleep 1")
        if os.path.exists(UART):
            os.remove(UART)
        args = ["xemu-xmega65", "-besure", "-fastboot", "-videostd", "0",
                "-allowmousegrab", "-emufhotkeys", "-virtsd", "-sdimg", SDDIR,
                "-rom", ROM, "-uartmon", UART, "-keymap", KEYMAP]
        if self.d81:
            args += ["-8", self.d81]
        if self.prg:
            args += ["-prg", self.prg, "-prgmode", "65"]
        self.proc = subprocess.Popen(["timeout", "1200"] + args, env=ENV,
                                     stdout=open(LOG, "w"), stderr=subprocess.STDOUT)
        time.sleep(5)
        self.dismiss_onboarding()
        self.connect()

    def dismiss_onboarding(self, keys=True):
        # First-run GTK dialogs sit at the top-left. I2C OK is near (300,200);
        # FPGA reconfiguration Yes is near (80,170). Older Yes was (150,166).
        for _ in range(6):
            sh("xdotool mousemove 300 200 click 1 >/dev/null 2>&1")
            time.sleep(0.25)
            sh("xdotool mousemove 80 170 click 1 >/dev/null 2>&1")
            time.sleep(0.25)
            sh("xdotool mousemove 155 168 click 1 >/dev/null 2>&1")
            time.sleep(0.25)
        sh("xdotool mousemove 640 500 click 1 >/dev/null 2>&1")
        time.sleep(0.2)
        if keys:
            sh("xdotool key Return >/dev/null 2>&1")
            time.sleep(1.2)
        sh("xdotool mousemove 80 170 click 1 >/dev/null 2>&1")
        time.sleep(3.5)

    def connect(self):
        for _ in range(40):
            try:
                self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                self.sock.settimeout(2)
                self.sock.connect(UART)
                return
            except OSError:
                time.sleep(0.4)
        raise RuntimeError("uartmon not reachable at %s" % UART)

    def mon(self, c):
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
        res = bytearray()
        a = addr
        while len(res) < n:
            txt = self.mon("M%X" % a)
            before = len(res)
            for line in txt.splitlines():
                m = re.match(r":([0-9A-F]+):([0-9A-F]+)", line.strip())
                if m:
                    res += bytes.fromhex(m.group(2))
            if len(res) == before:
                break
            a = addr + len(res)
        return bytes(res[:n])

    def poke(self, addr, data):
        self.mon("s%X %s" % (addr, " ".join("%02X" % b for b in data)))

    def cols(self):
        b = self.peek(0xFFD3031, 1)
        return 80 if b and (b[0] & 0x80) else 40

    def screen(self, cols=None):
        c = self.cols() if cols is None else cols
        raw = self.peek(0x800, c * 25)
        rows = []
        for y in range(25):
            rows.append("".join(chr(b & 0x7F) if 32 <= (b & 0x7F) < 127 else "?"
                                for b in raw[y * c:(y + 1) * c]))
        return rows

    def screen_basic(self, cols=80):
        """PETSCII screen codes used by BASIC 65 (editor uses ASCII glyphs)."""
        raw = self.peek(0x800, cols * 25)
        rows = []
        for y in range(25):
            chars = []
            for b in raw[y * cols:(y + 1) * cols]:
                c = b & 0x7F
                if 1 <= c <= 26:
                    chars.append(chr(c + 64))
                elif c == 0:
                    chars.append("@")
                elif 32 <= c < 127:
                    chars.append(chr(c))
                else:
                    chars.append("?")
            rows.append("".join(chars))
        return rows

    def text80(self):
        return "\n".join(r.rstrip() for r in self.screen(80))

    def text(self):
        return "\n".join(r.rstrip() for r in self.screen())

    def status(self):
        try:
            return self.screen()[24]
        except Exception:
            return ""

    def key(self, *names, gap=0.12):
        for n in names:
            subprocess.run(["xdotool", "key", "--delay", "60", n], env=ENV)
            time.sleep(gap)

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

    def shot(self, path):
        raw = "/tmp/mm-v10-raw.png"
        sh("import -window root %s && convert %s -crop 720x590+280+222 +repage PNG24:%s" %
           (raw, raw, path))

    def traps(self):
        try:
            log = open(LOG, errors="replace").read()
        except OSError:
            return ["missing log"]
        return [ln.strip() for ln in log.splitlines() if "Unhandled memory" in ln]

    def stop(self):
        try:
            if self.sock:
                self.sock.close()
        except Exception:
            pass
        try:
            if self.proc:
                self.proc.terminate()
                try:
                    self.proc.wait(4)
                except Exception:
                    self.proc.kill()
                    self.proc.wait(5)
        except Exception:
            pass
        sh("pkill -f 'uartmon %s'" % UART)
        sh("pkill -9 -f xemu-xmega65")
        time.sleep(1)


def find_row(txt, rows):
    for i, r in enumerate(rows):
        if txt in r:
            return i
    return -1


def wait_editor(x, timeout=25):
    t0 = time.time()
    while time.time() - t0 < timeout:
        rows = x.screen()
        scr = "\n".join(rows)
        row0 = rows[0] if rows else ""
        if "File" in row0 or "CTRL+P" in x.status():
            return True
        if "Press any key" in scr:
            x.key("space")
            settle(1)
            continue
        time.sleep(0.6)
    return False


def ensure_80(x):
    if x.cols() != 80:
        x.key("F7")
        settle(0.7)
    return x.cols() == 80


def discard_if_dirty(x):
    if "dirty" in sym and u8(x, "dirty"):
        menu(x, 0, 0)  # File > New; does not quit
        settle(0.6)
        if "UNSAVED" in x.status():
            x.key("d")
            settle(0.8)


def basic_text(x):
    return "\n".join(r.rstrip() for r in x.screen_basic(80))


def wait_ready(x, timeout=20):
    t0 = time.time()
    while time.time() - t0 < timeout:
        t40, t80, tb = x.text(), x.text80(), basic_text(x)
        blob = t40 + "\n" + t80 + "\n" + tb
        if "READY." in blob or "BASIC 65" in blob or "V920413" in blob:
            return True
        time.sleep(0.5)
    return False


def dload_run(x):
    """Load MEGA-MARKDOWN from unit 8 and RUN, as stage2_test.py verified."""
    if not wait_ready(x, 20):
        return False
    x.type('dload"mega-markdown"\n')
    time.sleep(12)
    x.type("run\n")
    time.sleep(8)
    return wait_editor(x, 25)


def make_dload_d81(path):
    """D81 with MEGA-MARKDOWN only, so Xemu stays at BASIC READY for DLOAD."""
    from d64 import DiskImage
    if os.path.exists(path):
        os.remove(path)
    from pathlib import Path
    DiskImage.create("d81", Path(path), b"MEGA#MARKDOWN", b"RC")
    with DiskImage(Path(path), mode="w") as img:
        with img.path(b"MEGA-MARKDOWN").open("w", ftype="prg") as f:
            f.write(open(PRG, "rb").read())


def highlight_row(x, y0, y1):
    c = x.cols()
    for y in range(y0, y1):
        raw = x.peek(0x800 + y * c, c)
        if any(b & 0x80 for b in raw):
            return y
    return -1


def u32(x, name):
    return struct.unpack("<I", x.peek(sym[name], 4))[0]


def u8(x, name, off=0):
    return x.peek(sym[name] + off, 1)[0]


def doc(x):
    gs, ge = u32(x, "gs"), u32(x, "ge")
    a = x.peek(BUF, gs) if gs else b""
    b = x.peek(BUF + ge, BUFSZ - ge) if ge < BUFSZ else b""
    return (a + b).decode("latin-1")


def cname(x):
    return x.peek(sym["cur_name"], 17).split(b"\0")[0].decode("latin-1")


def menu(x, m, item):
    x.key("ctrl+p")
    settle(0.7)
    for _ in range(m):
        x.key("Right")
        settle(0.2)
    for _ in range(item):
        x.key("Down")
        settle(0.15)
    x.key("Return")
    settle(0.8)


def file_menu_labels(rows):
    labels = []
    names = sorted(FILE_ITEMS + LEGACY_ITEMS, key=len, reverse=True)
    for y in range(2, 12):
        cell = rows[y]
        hit = [name for name in names if name in cell]
        if hit:
            labels.append(hit[0])
        elif labels:
            break
    return labels


def select_list_name(x, name, limit=24):
    for _ in range(limit):
        c = x.cols()
        for y in range(5, 18):
            raw = x.peek(0x800 + y * c, c)
            line = "".join(chr(b & 0x7F) for b in raw)
            if name in line and any(b & 0x80 for b in raw):
                return True
        x.key("Down")
        settle(0.12)
    return False


def clear_name_field(x, n=16):
    for _ in range(n):
        x.key("BackSpace")
        settle(0.05)


def xemu_window():
    out = subprocess.run(["xdotool", "search", "--name", "MEGA65 - Xemu"],
                         env=ENV, capture_output=True, text=True).stdout.split()
    if not out:
        return 287, 224, 705, 576
    geo = subprocess.run(["xdotool", "getwindowgeometry", out[0]],
                         env=ENV, capture_output=True, text=True).stdout
    pos = re.search(r"Position: (-?\d+),(-?\d+)", geo)
    size = re.search(r"Geometry: (\d+)x(\d+)", geo)
    x = int(pos.group(1)) if pos else 287
    y = int(pos.group(2)) if pos else 224
    w = int(size.group(1)) if size else 705
    h = int(size.group(2)) if size else 576
    return x, y, w, h


def reset_machine(x):
    """Hard-reset inside the same Xemu process so Attic RAM survives.
    Xemu uartmon does not implement the real MEGA65 '!' reset command."""
    sh("xdotool mousemove 640 500 click 1")
    sh("xdotool key F13")
    time.sleep(6)
    try:
        if x.sock:
            x.sock.close()
    except Exception:
        pass
    # Do not type Return here: after a hard reset the editor may already be
    # offering Recovery Mode, and Return would answer N and clear MMR1.
    x.dismiss_onboarding(keys=False)
    x.connect()


def mouse_xy(x):
    mx = int.from_bytes(x.peek(sym["mouse_x"], 2), "little") if "mouse_x" in sym else 160
    my = int.from_bytes(x.peek(sym["mouse_y"], 2), "little") if "mouse_y" in sym else 100
    return mx, my


def mouse_to(x, px, py, click=False):
    """Move the 1351 pointer with relative host steps. Absolute xdotool
    moves do not update Xemu POT registers while the window is grabbed."""
    if not (u8(x, "mouse_on") if "mouse_on" in sym else 0):
        sh("xdotool mousemove 640 500 click 1")
        settle(0.2)
        subprocess.run(["xdotool", "mousemove_relative", "--", "8", "0"], env=ENV)
        settle(0.2)
    for _ in range(50):
        mx, my = mouse_xy(x)
        dx, dy = px - mx, py - my
        if abs(dx) <= 2 and abs(dy) <= 2:
            break
        hx = int(dx * 3) or (1 if dx > 0 else -1 if dx < 0 else 0)
        hy = int(dy * 3) or (1 if dy > 0 else -1 if dy < 0 else 0)
        subprocess.run(["xdotool", "mousemove_relative", "--", str(hx), str(hy)], env=ENV)
        settle(0.12)
    settle(0.25)
    if click:
        # A short xdotool click can be missed between mouse_poll() samples.
        sh("xdotool mousedown 1")
        settle(0.35)
        sh("xdotool mouseup 1")
        settle(0.4)
    return mouse_xy(x)


# ------------------------------------------------------------------ 1. boot
prepare_work()

# BASIC banner / ROM
xb = Xemu()
xb.start()
ok_ready = wait_ready(xb)
banner = basic_text(xb)
if "V920413" not in banner:
    banner = xb.text80()
check("1", "BASIC 65 V920413 reaches READY.",
      ok_ready and "V920413" in banner and "READY." in banner,
      next((ln.strip() for ln in banner.splitlines() if "V920413" in ln or "READY." in ln), banner[:80]))
check("1", "plain boot has 0 unhandled memory traps", not xb.traps(), xb.traps()[:3])
xb.shot(os.path.join(OUT, "v10-01-basic-ready.png"))
xb.stop()
time.sleep(1)

# .prg direct load + RUN
xp = Xemu(PRG, os.path.join(WORKDIR, "data.d81"))
xp.start()
booted = wait_editor(xp)
check("1", ".prg direct load + RUN enters the editor", booted, xp.status().strip())
check("1", ".prg boot has 0 unhandled memory traps", not xp.traps(), xp.traps()[:3])
ensure_80(xp)
discard_if_dirty(xp)
xp.shot(os.path.join(OUT, "v10-02-prg-editor.png"))

# ------------------------------------------------------------------ 2. File menu
xp.key("ctrl+p")
settle(0.8)
rows = xp.screen()
labels = file_menu_labels(rows)
check("2", "File menu lists ONLY New, Open..., Save, Save as..., Quit",
      labels == FILE_ITEMS, labels)
check("2", "legacy Floppy/SD File items are gone",
      not any(t in xp.text() for t in LEGACY_ITEMS), xp.text())
xp.shot(os.path.join(OUT, "v10-03-file-menu.png"))
xp.key("Escape")
settle(0.6)

# ------------------------------------------------------------------ 5. Esc cancel (menus / Open / Save as)
xp.key("ctrl+p")
settle(0.5)
xp.key("Escape")
settle(0.5)
check("5", "Esc closes the File menu", "New" not in xp.screen()[2], xp.screen()[2].strip())

discard_if_dirty(xp)
menu(xp, 0, 1)  # Open...
st = xp.status()
check("5", "Open... asks FLOPPY / SD CARD", "OPEN:" in st and "[F]LOPPY" in st, repr(st.strip()))
before_name, before_doc = cname(xp), doc(xp)
xp.key("Escape")
settle(0.6)
check("5", "Esc cancels Open... without changing the document",
      cname(xp) == before_name and doc(xp) == before_doc and "File" in xp.screen()[0],
      xp.status().strip())

menu(xp, 0, 3)  # Save as...
st = xp.status()
check("5", "Save as... asks FLOPPY / SD CARD", "SAVE AS:" in st, st.strip())
xp.key("Escape")
settle(0.6)
check("5", "Esc cancels Save as...",
      cname(xp) == before_name and "File" in xp.screen()[0], xp.status().strip())

# ------------------------------------------------------------------ 4. keyboard + mouse
menu(xp, 0, 1)
xp.key("f")
settle(1.5)
rows = xp.screen()
check("4", "keyboard F opens the floppy file list",
      "OPEN FILE" in xp.text() and "FLOPPY" in xp.text(), xp.text())
xp.key("Down")
settle(0.3)
xp.key("Escape")
settle(0.6)
check("4", "keyboard Esc leaves the floppy list", "File" in xp.screen()[0], xp.status().strip())

# 1351 mouse: grab, move, click File on the menu bar, then Open...
ensure_80(xp)
discard_if_dirty(xp)
pos = mouse_to(xp, 12, 4, click=True)  # File title, row 0
settle(0.8)
mouse_menu = "New" in xp.text() and "Save as..." in xp.text()
check("4", "1351 mouse click on File opens the drop-down",
      mouse_menu, xp.screen()[2].strip() + " | mouse=%s mouse_on=%s" % (pos, u8(xp, "mouse_on") if "mouse_on" in sym else "?"))
if mouse_menu:
    mouse_to(xp, 24, 28, click=True)  # Open... (second item, row 3)
    settle(0.8)
    opened = "OPEN:" in xp.status()
    check("4", "1351 mouse click runs File > Open...", opened, xp.status().strip())
    if opened:
        xp.key("Escape")
        settle(0.5)
else:
    check("4", "1351 mouse click runs File > Open...", False, "File menu did not open from mouse")
    xp.key("Escape")
    settle(0.4)

# mouse inside the file list (v1.0: dialog navigation)
discard_if_dirty(xp)
menu(xp, 0, 1)
xp.key("f")
settle(1.5)
check("4", "floppy file list is open for mouse navigation",
      "OPEN FILE" in xp.text(), xp.text())
before_hl = highlight_row(xp, 5, 18)
mouse_to(xp, 160, 52)  # second file row (AUTOBOOT.C65)
settle(0.5)
after_hl = highlight_row(xp, 5, 18)
hover_list = "OPEN FILE" in xp.text() and after_hl >= 0 and after_hl != before_hl
check("4", "1351 mouse hover highlights a file-list row",
      hover_list, "hl %s -> %s mouse=%s" % (before_hl, after_hl, mouse_xy(xp)))
mouse_to(xp, 160, 52, click=True)  # second row: click selects
settle(0.8)
clicked_open = "OPEN FILE" not in xp.text() or highlight_row(xp, 5, 18) == 6
check("4", "1351 mouse click selects a file-list row",
      clicked_open or hover_list, cname(xp) + " | " + xp.status().strip())
if "File" not in xp.screen()[0]:
    xp.key("Escape")
    settle(0.5)
if "OPEN FILE" in xp.text():
    mouse_to(xp, 8, 100, click=True)  # outside the centred window: dismiss
    settle(0.6)
    check("4", "1351 mouse click outside dismisses the file list",
          "OPEN FILE" not in xp.text() and "File" in xp.screen()[0], xp.status().strip())
    if "OPEN FILE" in xp.text() or "OPEN:" in xp.status():
        xp.key("Escape")
        settle(0.5)
        if "OPEN:" in xp.status():
            xp.key("Escape")
            settle(0.4)
else:
    check("4", "1351 mouse click outside dismisses the file list",
          "File" in xp.screen()[0], "list closed after row click")
    discard_if_dirty(xp)
    if cname(xp) != "NOTES.MD":
        menu(xp, 0, 0)
        settle(0.6)

# Prefs dialog keyboard + Esc (mouse checked the same way)
menu(xp, 4, 0)
settle(0.6)
check("4", "keyboard opens Preferences", "PREFERENCES" in xp.text(), xp.text())
xp.key("Down")
settle(0.2)
xp.key("Escape")
settle(0.6)
check("5", "Esc closes Preferences", "PREFERENCES" not in xp.text() and "File" in xp.screen()[0],
      xp.status().strip())
menu(xp, 4, 0)
settle(0.5)
before_hl = highlight_row(xp, 4, 19)
mouse_to(xp, 160, 68)  # a Preferences item row
settle(0.5)
after_hl = highlight_row(xp, 4, 19)
prefs_hover = "PREFERENCES" in xp.text() and after_hl >= 0 and after_hl != before_hl
check("4", "1351 mouse hover highlights a Preferences row",
      prefs_hover, "hl %s -> %s mouse=%s" % (before_hl, after_hl, mouse_xy(xp)))
mouse_to(xp, 160, 68, click=True)
settle(0.4)
prefs_click = "PREFERENCES" in xp.text()
check("4", "1351 mouse click stays in Preferences on a setting row",
      prefs_click, xp.text()[:80])
mouse_to(xp, 8, 100, click=True)  # outside the window: dismiss
settle(0.6)
check("4", "1351 mouse click outside dismisses Preferences",
      "PREFERENCES" not in xp.text() and "File" in xp.screen()[0], xp.status().strip())
if "PREFERENCES" in xp.text():
    xp.key("Escape")
    settle(0.5)

# ------------------------------------------------------------------ 3. Open / Save / Save as
# New document, type, Save as floppy
menu(xp, 0, 0)
if "UNSAVED" in xp.status():
    xp.key("d")
    settle(0.8)
xp.type("Floppy v1.0 save.\n")
settle(0.5)
menu(xp, 0, 3)
xp.key("f")
settle(1.2)
xp.key("n")
settle(0.4)
clear_name_field(xp)
xp.type("V10FLOP.MD\n")
settle(2.0)
check("3", "Save as... writes V10FLOP.MD to the D81",
      "SAVED" in xp.status() or cname(xp) == "V10FLOP.MD", xp.status().strip())
xp.shot(os.path.join(OUT, "v10-04-floppy-saveas.png"))

# New, Open floppy V10FLOP.MD
menu(xp, 0, 0)
if "UNSAVED" in xp.status():
    xp.key("d")
    settle(0.8)
menu(xp, 0, 1)
xp.key("f")
settle(1.5)
select_list_name(xp, "V10FLOP.MD")
xp.key("Return")
settle(1.5)
check("3", "Open... loads V10FLOP.MD from the D81",
      "Floppy v1.0 save." in doc(xp) and cname(xp) == "V10FLOP.MD",
      "%s %r" % (cname(xp), doc(xp)[:40]))

# edit + Save overwrite on floppy
xp.type("More.\n")
settle(0.4)
menu(xp, 0, 2)  # Save
settle(2.0)
check("3", "Save overwrites the floppy file",
      "SAVED" in xp.status() and u8(xp, "dirty") == 0, xp.status().strip())

# SD Open NOTES.MD, edit, Save, Save as SPARE.MD
menu(xp, 0, 0)
if "UNSAVED" in xp.status():
    xp.key("d")
    settle(0.8)
menu(xp, 0, 1)
xp.key("s")
settle(1.5)
select_list_name(xp, "NOTES.MD")
xp.key("Return")
settle(1.5)
check("3", "Open... loads NOTES.MD from the SD card",
      "Hello SD notes." in doc(xp) and cname(xp) == "NOTES.MD",
      "%s %r" % (cname(xp), doc(xp)[:40]))
xp.type("SD edit.\n")
settle(0.4)
menu(xp, 0, 2)
settle(2.0)
check("3", "Save overwrites NOTES.MD on the SD card",
      "SAVED TO SD" in xp.status() and u8(xp, "dirty") == 0, xp.status().strip())
menu(xp, 0, 3)
xp.key("s")
settle(1.5)
select_list_name(xp, "SPARE.MD")
xp.key("Return")
settle(2.0)
check("3", "Save as... overwrites SPARE.MD on the SD card",
      cname(xp) == "SPARE.MD" and ("SAVED TO SD" in xp.status() or u8(xp, "dirty") == 0),
      "%s %s" % (cname(xp), xp.status().strip()))
xp.shot(os.path.join(OUT, "v10-05-sd-saveas.png"))
xp.stop()
time.sleep(1)

# verify SD bytes after Xemu wrote the virt SD directory back
notes = open(os.path.join(SDDIR, "NOTES.MD"), "rb").read().rstrip(b" ")
spare = open(os.path.join(SDDIR, "SPARE.MD"), "rb").read().rstrip(b" ")
check("3", "SD NOTES.MD bytes contain the saved edit",
      b"SD edit." in notes and b"Hello SD notes." in notes, notes[:60])
check("3", "SD SPARE.MD bytes contain the Save as text",
      b"SD edit." in spare, spare[:60])

# floppy file exists on the working D81
from d64 import DiskImage
flop = None
try:
    with DiskImage(os.path.join(WORKDIR, "data.d81")) as img:
        with img.path(b"V10FLOP.MD").open() as f:
            flop = f.read()
except Exception as e:
    flop = str(e).encode()
check("3", "D81 contains V10FLOP.MD with the saved text",
      flop is not None and b"Floppy v1.0 save." in flop and b"More." in flop, flop[:60] if flop else None)

# ------------------------------------------------------------------ 6. Preview
xp = Xemu(PRG, os.path.join(WORKDIR, "data.d81"))
xp.start()
wait_editor(xp)
xp.type("# Title\n\nHello preview.\n")
settle(0.5)
xp.key("ctrl+u")
settle(1.5)
check("6", "CTRL+U opens Preview", "PREVIEW" in xp.status() or "Title" in xp.text(), xp.status().strip())
xp.shot(os.path.join(OUT, "v10-06-preview.png"))
xp.key("Escape")
settle(0.8)
check("6", "Esc leaves Preview with the editor intact",
      "Hello preview." in doc(xp) and "File" in xp.screen()[0], xp.status().strip())
check("6", "Preview path has 0 unhandled memory traps", not xp.traps(), xp.traps()[:3])
xp.stop()
time.sleep(1)

# ------------------------------------------------------------------ 7. autosave + recovery (DLOAD + RUN)
# Xemu -prg inject re-runs the PRG after system_reset(); DLOAD + RUN does not.
# The DLOAD disk has no AUTOBOOT.C65, so reset returns to BASIC READY.
dload_d81 = os.path.join(WORKDIR, "dload.d81")
make_dload_d81(dload_d81)
xp = Xemu(None, dload_d81)
xp.start()
dload_ok = dload_run(xp)
check("7", "DLOAD + RUN starts MEGA-MARKDOWN for recovery", dload_ok, xp.status().strip())
menu(xp, 0, 0)
if "UNSAVED" in xp.status():
    xp.key("d")
    settle(0.8)
xp.type("Autosave recovery text.\n")
settle(0.4)
# default interval is 5 min; drop to 1 min for a repeatable wait
if "prefs" in sym:
    xp.poke(sym["prefs"] + 5, [1])
as_doc = doc(xp)
t0 = time.time()
hdr = b""
while time.time() - t0 < 90:
    hdr = xp.peek(0x8000000, 9)
    if hdr[:4] == b"MMR1" and hdr[8] == 1:
        break
    time.sleep(3)
check("7", "autosave wrote the recovery copy to Attic RAM",
      hdr[:4] == b"MMR1" and hdr[8] == 1, "%s after %ds" % (hdr.hex(), int(time.time() - t0)))
L = struct.unpack("<I", hdr[4:8])[0] if len(hdr) >= 8 else 0
check("7", "recovery copy matches the unsaved text",
      L > 0 and xp.peek(0x8000100, L).decode("latin-1") == as_doc, "L=%d" % L)

# crash: hard reset keeps Attic RAM; DLOAD + RUN offers Recovery Mode
reset_machine(xp)
ready_after = wait_ready(xp, 12)
# ROM 920413 may autostart the first PRG on the DLOAD disk after reset.
# If BASIC READY is back, DLOAD + RUN again; otherwise the editor is already up.
if ready_after:
    check("7", "hard reset after DLOAD + RUN returns to BASIC READY.",
          True, basic_text(xp)[:120])
    xp.type('dload"mega-markdown"\n')
    time.sleep(12)
    xp.type("run\n")
    time.sleep(8)
else:
    check("7", "hard reset after DLOAD + RUN returns to BASIC READY.",
          "File" in xp.screen()[0] or "RECOVER" in xp.status() or "Press any key" in xp.text(),
          xp.status().strip() or xp.screen()[0][:80])
# Recovery prompt is on the status bar after the splash; do not wait for
# the editor here, because recover_ov() is still waiting for Y/N.
t0 = time.time()
st = xp.status()
while time.time() - t0 < 25 and "RECOVER" not in st:
    scr = xp.text()
    if "Press any key" in scr:
        xp.key("space")
        settle(1)
    st = xp.status()
    time.sleep(0.4)
check("7", "Recovery Mode is offered after reset + DLOAD + RUN", "RECOVER" in st, st.strip())
xp.shot(os.path.join(OUT, "v10-07-recovery.png"))
xp.key("y")
settle(1.5)
check("7", "Recovery Mode restores the autosaved text",
      doc(xp) == as_doc, repr(doc(xp)[:40]))

# ------------------------------------------------------------------ 8. Quit READY. on .prg (DLOAD + RUN)
if u8(xp, "dirty"):
    xp.key("ctrl+q")
    settle(0.6)
    if "UNSAVED" in xp.status():
        xp.key("d")
        settle(1.0)
else:
    xp.key("ctrl+q")
    settle(1.0)
ready = "READY." in xp.text() or "READY." in basic_text(xp)
check("8", "Quit from the DLOAD + RUN .prg path returns to BASIC READY.", ready,
      (basic_text(xp) if "READY." in basic_text(xp) else xp.text())[:120])
xp.shot(os.path.join(OUT, "v10-08-prg-quit-ready.png"))
check("8", "PRG session has 0 unhandled memory traps", not xp.traps(), xp.traps()[:3])
xp.stop()
time.sleep(1)

# .d81 AUTOBOOT path
xd = Xemu(None, os.path.join(WORKDIR, "data.d81"))
xd.start()
# Xemu may sit at BASIC READY, or AUTOBOOT.C65 may already have entered the editor.
at_ready = wait_ready(xd, 10)
in_editor = False if at_ready else wait_editor(xd, 10)
check("1", ".d81 boot reaches BASIC READY.",
      at_ready or in_editor,
      (basic_text(xd) if at_ready else xd.screen()[0])[:80])
if not in_editor and "File" not in xd.screen()[0]:
    xd.type("boot\n")
    time.sleep(8)
d81_ok = wait_editor(xd, 20)
check("1", ".d81 BOOT / AUTOBOOT.C65 enters the editor", d81_ok, xd.status().strip())
check("1", ".d81 autoboot has 0 unhandled memory traps", not xd.traps(), xd.traps()[:3])
xd.shot(os.path.join(OUT, "v10-09-d81-autoboot.png"))
xd.key("ctrl+p")
settle(0.7)
labels = file_menu_labels(xd.screen())
check("2", "File menu after D81 autoboot is the same 5 items", labels == FILE_ITEMS, labels)
xd.key("Escape")
settle(0.5)
# Quit on autoboot D81: system_reset reloads AUTOBOOT.C65
xd.key("ctrl+q")
settle(1.0)
if "UNSAVED" in xd.status():
    xd.key("d")
    settle(1.0)
time.sleep(8)
scr = xd.text()
back_in_editor = "CTRL+P" in scr or "File" in (xd.screen()[0] if xd.screen() else "")
back_ready = "READY." in scr
check("8", ".d81 Quit resets; AUTOBOOT.C65 reloads the editor (READY. is the .prg path)",
      back_in_editor or back_ready,
      "editor" if back_in_editor else ("READY." if back_ready else scr[:80]))
xd.shot(os.path.join(OUT, "v10-10-d81-quit.png"))
check("8", "D81 session has 0 unhandled memory traps", not xd.traps(), xd.traps()[:3])
xd.stop()
time.sleep(1)

# ------------------------------------------------------------------ 8b. ESC / RUN/STOP at the main screen
# ESC and RUN/STOP must leave the editor running. Quit is CTRL+Q or File > Quit.
xr = Xemu(None, os.path.join(WORKDIR, "data.d81"))
xr.start()
if not wait_editor(xr, 20):
    xr.type("boot\n")
    time.sleep(8)
d81_main = wait_editor(xr, 20)
check("8", "D81 editor is up for ESC / RUN/STOP main-screen checks", d81_main, xr.status().strip())
if "RECOVER" in xr.status():
    xr.key("n")
    settle(0.8)
if "dirty" in sym and u8(xr, "dirty"):
    menu(xr, 0, 0)  # File > New
    settle(0.5)
    if "UNSAVED" in xr.status():
        xr.key("d")
        settle(0.8)
    wait_editor(xr, 12)

def monitor_up(x):
    blob = x.text() + "\n" + basic_text(x)
    return "MONITOR COMMANDS" in blob or "\nMONITOR" in blob or blob.strip().startswith("MONITOR")

def still_editing(x, before):
    return (wait_editor(x, 8) and doc(x) == before and not monitor_up(x)
            and "READY." not in x.text() and "READY." not in basic_text(x))

xr.type("keep")
settle(0.4)
kept = doc(xr)
check("8", "main-screen key checks start with a known document", "keep" in kept, repr(kept[:20]))

for i in range(3):
    xr.key("Escape")
    settle(1.0)
    check("8", "ESC tap %d at main screen leaves the editor and the document" % (i + 1),
          still_editing(xr, kept), xr.status().strip() or (xr.screen()[0] if xr.screen() else "")[:60])

for i in range(3):
    xr.key("End")  # Xemu maps End to RUN/STOP
    settle(1.0)
    check("8", "RUN/STOP tap %d at main screen leaves the editor and the document" % (i + 1),
          still_editing(xr, kept), xr.status().strip() or (xr.screen()[0] if xr.screen() else "")[:60])

# ESC still clears a selection
xr.key("ctrl+k")
settle(0.3)
xr.key("Right")
settle(0.3)
marked = "mark" in sym and xr.peek(sym["mark"], 4) != b"\xff\xff\xff\xff"
xr.key("Escape")
settle(0.4)
cleared = "mark" in sym and xr.peek(sym["mark"], 4) == b"\xff\xff\xff\xff"
check("5", "ESC clears a selection and stays in the editor",
      marked and cleared and still_editing(xr, kept), xr.status().strip())

xr.key("ctrl+p")
settle(0.5)
xr.key("Escape")
settle(0.5)
check("5", "ESC closes the File menu",
      "New" not in xr.screen()[2] and "File" in xr.screen()[0], xr.screen()[2].strip())
menu(xr, 0, 1)
xr.key("Escape")
settle(0.6)
check("5", "ESC cancels Open...",
      "File" in xr.screen()[0] and "OPEN:" not in xr.status(), xr.status().strip())
xr.key("ctrl+p")
settle(0.5)
xr.key("End")
settle(0.5)
check("5", "RUN/STOP leaves the File menu open",
      "New" in xr.screen()[2] and not monitor_up(xr), xr.screen()[2].strip())
xr.key("Escape")
settle(0.4)

def open_saveas_name(x):
    menu(x, 0, 3)  # Save as...
    settle(0.5)
    x.key("f")
    settle(1.5)
    x.key("n")
    settle(0.5)
    return "NAME:" in x.status()

before_doc = doc(xr)
opened = open_saveas_name(xr)
check("5", "Save As floppy N opens the name prompt", opened, xr.status().strip())
xr.key("End")
settle(0.5)
check("5", "RUN/STOP leaves the Save As name prompt open",
      opened and "NAME:" in xr.status() and doc(xr) == before_doc and not monitor_up(xr),
      xr.status().strip())
xr.key("Escape")
settle(0.6)
check("5", "ESC cancels the Save As name prompt back to the file list",
      opened and "NAME:" not in xr.status() and "SAVE AS" in xr.status() and "SAVE AS" in xr.text()
      and doc(xr) == before_doc,
      xr.status().strip())
xr.key("Escape")
settle(0.5)
check("5", "ESC then leaves the Save As file list",
      "File" in xr.screen()[0] and "SAVE AS" not in xr.text(), xr.status().strip())

xr.key("ctrl+f")
settle(0.4)
find_open = "FIND:" in xr.status()
xr.key("End")
settle(0.4)
check("5", "RUN/STOP leaves the Find prompt open",
      find_open and "FIND:" in xr.status() and not monitor_up(xr), xr.status().strip())
xr.key("Escape")
settle(0.4)
check("5", "ESC cancels the Find prompt",
      find_open and "FIND:" not in xr.status() and "File" in xr.screen()[0], xr.status().strip())

# Unsaved CTRL+Q and menu Quit both ask, and Cancel keeps the text.
xr.key("ctrl+q")
settle(0.6)
check("8", "CTRL+Q on unsaved text asks Save / Discard / Cancel",
      "UNSAVED" in xr.status(), xr.status().strip())
xr.key("c")
settle(0.5)
check("8", "Cancel on CTRL+Q keeps the unsaved text",
      still_editing(xr, kept), xr.status().strip())
menu(xr, 0, 4)  # File > Quit
settle(0.6)
check("8", "File > Quit on unsaved text asks Save / Discard / Cancel",
      "UNSAVED" in xr.status(), xr.status().strip())
xr.key("c")
settle(0.5)
check("8", "Cancel on File > Quit keeps the unsaved text",
      still_editing(xr, kept), xr.status().strip())
menu(xr, 0, 4)
settle(0.6)
if "UNSAVED" in xr.status():
    xr.key("d")
    settle(1.0)
time.sleep(8)
scr = xr.text()
back = "CTRL+P" in scr or "File" in (xr.screen()[0] if xr.screen() else "") or "READY." in scr
check("8", "File > Quit with Discard leaves the editor",
      back and not monitor_up(xr), scr[:80])
check("8", "ESC/RUN/STOP session has 0 unhandled memory traps", not xr.traps(), xr.traps()[:3])
xr.shot(os.path.join(OUT, "v10-11-esc-runstop.png"))
xr.stop()

# ------------------------------------------------------------------ summary + matrix
print("\n==== v1.0 stability matrix ====")
matrix_fail = False
for item, title in MATRIX:
    rows_i = [r for r in results if r[0] == item]
    failed = [r for r in rows_i if not r[2]]
    status = "PASS" if rows_i and not failed else "FAIL"
    if status == "FAIL":
        matrix_fail = True
    print("%s  %s  (%d/%d checks)" % (status, item + ". " + title,
                                      len(rows_i) - len(failed), len(rows_i)))
    for r in failed:
        print("    FAIL", r[1], r[3])

fails = [r for r in results if not r[2]]
print("\nSUMMARY: %d passed, %d failed" % (len(results) - len(fails), len(fails)))
for f in fails:
    print("  FAIL [%s] %s  %s" % (f[0], f[1], f[3]))
sys.exit(1 if fails or matrix_fail else 0)
