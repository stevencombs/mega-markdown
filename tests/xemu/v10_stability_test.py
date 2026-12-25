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

On a .prg, Quit returns to BASIC READY. On an autoboot .d81, system_reset()
reloads AUTOBOOT.C65. ROM 920413 warm-start is not patched here.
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

    def dismiss_onboarding(self):
        # First-run GTK dialogs sit at the top-left; Yes is near (150,166).
        for _ in range(4):
            sh("xdotool mousemove 155 168 click 1 >/dev/null 2>&1")
            time.sleep(0.4)
        sh("xdotool mousemove 640 500 click 1 >/dev/null 2>&1")
        time.sleep(0.2)
        sh("xdotool key Return >/dev/null 2>&1")
        time.sleep(1.2)
        sh("xdotool mousemove 150 166 click 1 >/dev/null 2>&1")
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
        scr = x.text()
        if "CTRL+P" in scr or "NOTES.MD" in x.status() or "File" in (x.screen()[0] if x.screen() else ""):
            if "Press any key" in scr:
                x.key("space")
                settle(1)
            return True
        if "Press any key" in scr:
            x.key("space")
            settle(1)
        time.sleep(0.6)
    return False


def wait_ready(x, timeout=20):
    t0 = time.time()
    while time.time() - t0 < timeout:
        t40, t80 = x.text(), x.text80()
        if "READY." in t40 or "READY." in t80 or "BASIC 65" in t40 or "BASIC 65" in t80 or "V920413" in t80:
            return True
        time.sleep(0.5)
    return False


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
    x.dismiss_onboarding()
    x.connect()


def click_emu(x, px, py):
    """Click inside the Xemu window. MEGA65 pixels are 320x200."""
    ox, oy, ww, wh = xemu_window()
    wx = ox + int(px * ww / 320)
    wy = oy + int(py * wh / 200)
    sh("xdotool mousemove %d %d click 1" % (wx, wy))
    settle(0.3)


def move_emu(px, py):
    ox, oy, ww, wh = xemu_window()
    wx = ox + int(px * ww / 320)
    wy = oy + int(py * wh / 200)
    sh("xdotool mousemove %d %d" % (wx, wy))
    settle(0.2)


# ------------------------------------------------------------------ 1. boot
prepare_work()

# BASIC banner / ROM
xb = Xemu()
xb.start()
ok_ready = wait_ready(xb)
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

menu(xp, 0, 1)  # Open...
st = xp.status()
check("5", "Open... asks FLOPPY / SD CARD", "OPEN" in st and "FLOPPY" in st, repr(st.strip()))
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
sh("xdotool mousemove 640 500 click 1")  # grab
settle(0.3)
move_emu(40, 8)   # File title area
settle(0.4)
click_emu(xp, 40, 8)
settle(0.8)
mouse_menu = "New" in xp.text() and "Save as..." in xp.text()
check("4", "1351 mouse click on File opens the drop-down",
      mouse_menu, xp.screen()[2].strip() + " | mouse_on=%s" % (u8(xp, "mouse_on") if "mouse_on" in sym else "?"))
if mouse_menu:
    # click Open... (second item, row 3)
    click_emu(xp, 50, 28)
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
menu(xp, 0, 1)
xp.key("f")
settle(1.5)
before = xp.text()
click_emu(xp, 160, 80)  # a file row in the centred list
settle(0.5)
after = xp.text()
mouse_list = after != before or "OPEN FILE" in after
# A real pass needs the highlight or the opened file to change from the click.
# Keyboard remains the fallback if the overlay still waits only for keys.
# Highlight change or a completed open counts; a click that only closes the
# window is not dialog navigation.
mouse_nav = after != before and ("OPEN FILE" in after or cname(xp) != "NOTES.MD")
check("4", "1351 mouse navigates the Open file dialog",
      mouse_nav, "keyboard-only file overlay" if not mouse_nav else cname(xp))
if "OPEN FILE" in xp.text() or "OPEN:" in xp.status():
    xp.key("Escape")
    settle(0.5)
    if "OPEN:" in xp.status():
        xp.key("Escape")
        settle(0.4)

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
before_prefs = xp.text()
click_emu(xp, 160, 70)
settle(0.4)
after_prefs = xp.text()
# A pass needs the click to move the highlight or change a value.
prefs_changed = after_prefs != before_prefs and "PREFERENCES" in after_prefs
check("4", "1351 mouse navigates the Preferences dialog",
      prefs_changed,
      "Preferences overlay waits for keys only" if "PREFERENCES" in after_prefs else after_prefs[:80])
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

# ------------------------------------------------------------------ 7. autosave + recovery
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

# crash: reset, reload PRG from the D81, accept recovery
reset_machine(xp)
# -prg may re-inject and RUN after the hard reset; otherwise DLOAD from the D81.
if wait_ready(xp, 8):
    xp.type('dload"mega-markdown"\n')
    time.sleep(10)
    xp.type("run\n")
    time.sleep(6)
wait_editor(xp, 20)
st = xp.status()
check("7", "Recovery Mode is offered after reset + RUN", "RECOVER" in st, st.strip())
xp.shot(os.path.join(OUT, "v10-07-recovery.png"))
xp.key("y")
settle(1.5)
check("7", "Recovery Mode restores the autosaved text",
      doc(xp) == as_doc, repr(doc(xp)[:40]))

# ------------------------------------------------------------------ 8. Quit READY. on .prg
if u8(xp, "dirty"):
    xp.key("Escape")
    settle(0.6)
    if "UNSAVED" in xp.status():
        xp.key("d")
        settle(1.0)
else:
    xp.key("Escape")
    settle(1.0)
ready = "READY." in xp.text()
check("8", "Quit from the .prg path returns to BASIC READY.", ready,
      (xp.text80() if "READY." in xp.text80() else xp.text())[:120])
xp.shot(os.path.join(OUT, "v10-08-prg-quit-ready.png"))
check("8", "PRG session has 0 unhandled memory traps", not xp.traps(), xp.traps()[:3])
xp.stop()
time.sleep(1)

# .d81 AUTOBOOT path
xd = Xemu(None, os.path.join(WORKDIR, "data.d81"))
xd.start()
wait_ready(xd, 15)
check("1", ".d81 boot reaches BASIC READY.", "READY." in xd.text(), xd.text().splitlines()[0] if xd.text() else "")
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
xd.key("Escape")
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
