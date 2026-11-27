"""MEGA#Markdown v1.0/v1.01/v1.02 Stage 3 end-to-end test in Xemu: loading screen
(80-column balanced rainbow strips, start-up and Help > About), Preferences
(4 editor themes, preview themes, status bar toggles, line endings, SID
sounds, autosave interval, MM.CFG save + load at start-up), RTC date and
clock on the status bar, the file browser (floppy D81 and SD card), the
unsaved-changes prompt on New / Open / Quit, LF vs CRLF saves checked byte
by byte, autosave to Attic RAM and crash recovery after a hard reset, and a
DLOAD + RUN of the single PRG with its overlay store.

usage: v1_full_test.py <prg> <elf> <outdir> <sd.img> <data.d81>
data.d81 must hold the MEGA-MARKDOWN PRG (the build's .d81 works); sd.img a
64 KB NOTES.MD in the root. Needs MM_ROM and an Xvfb display (see README).
Run stage1_test.py and stage2_test.py as well for the regression checks.
"""
import sys, os, struct, subprocess, time
from xm import Xemu

PRG, ELF, OUT, SD, D81 = sys.argv[1:6]
os.makedirs(OUT, exist_ok=True)
NM = os.environ.get("NM", "llvm-nm")
sym = {}
for l in subprocess.run([NM, ELF], capture_output=True, text=True).stdout.splitlines():
    f = l.split()
    if len(f) == 3:
        sym[f[2]] = int(f[0], 16)
BUF, BUFSZ = 0x40000, 0x14000
TITLE = "MEGA#Markdown v1.03"
results = []
P_THEME, P_PTHEME, P_CRLF, P_AS, P_ASMIN, P_SOUND, P_SPLASH = 1, 2, 3, 4, 5, 6, 7
P_DATE, P_CLOCK, P_COUNTS, P_POS, P_FILE, P_ASI, P_LNUM = 8, 9, 10, 11, 12, 13, 14


def check(name, cond, info=""):
    results.append((name, bool(cond), info))
    print(("PASS " if cond else "FAIL ") + name + ("  [" + str(info) + "]" if info != "" else ""), flush=True)


def settle(t=0.6):
    time.sleep(t)


x = Xemu(PRG, SD, D81)


def u8(s, off=0):
    return x.peek(sym[s] + off, 1)[0]


def u32(s):
    return struct.unpack("<I", x.peek(sym[s], 4))[0]


def doc():
    gs, ge = u32("gs"), u32("ge")
    a = x.peek(BUF, gs) if gs else b""
    b = x.peek(BUF + ge, BUFSZ - ge) if ge < BUFSZ else b""
    return (a + b).decode("latin-1")


def raw(row):
    c = x.cols()
    return x.peek(0x800 + row * c, c)


def find_row(txt, rows=None):
    rows = rows or x.screen()
    for i, r in enumerate(rows):
        if txt in r:
            return i
    return -1


def vic(r):
    return x.peek(0xFFD3000 + r, 1)[0]


def pc_ok():
    r = x.regs()
    return (bool(r), " ".join(r[:2]))


def cname():
    return x.peek(sym["cur_name"], 17).split(b"\0")[0].decode()


def menu(m, item):
    """Open drop-down menu m (0 File .. 5 Help) and run item."""
    x.key("ctrl+p"); settle(0.7)
    for _ in range(m):
        x.key("Right"); settle(0.25)
    for _ in range(item):
        x.key("Down"); settle(0.15)
    x.key("Return"); settle(0.8)


def prefs_open():
    menu(4, 0)
    settle(0.5)


def prefs_change(item, presses=1, key="Right", close=True):
    prefs_open()
    for _ in range(item):
        x.key("Down"); settle(0.12)
    for _ in range(presses):
        x.key(key); settle(0.3)
    if close:
        x.key("Escape"); settle(1.0)


def rtc():
    b = x.peek(0xFFD7110, 6)
    return b



# v1.02: the file selector is a framed window (rows 3-20): 56 wide in 80
# columns, 38 in 40; header on row 4, files on rows 5-17.
FW_Y = 3


def fw_x():
    return (x.cols() - (56 if x.cols() == 80 else 38)) // 2


def fw_names(rows):
    fx = fw_x()
    w = 56 if x.cols() == 80 else 38
    return [r[fx + 1:fx + w - 1].strip() for r in rows[FW_Y + 2:FW_Y + 15] if r[fx + 1:fx + w - 1].strip()]

x.start()
check("v1.02 starts (menu bar + status bar)", "File" in x.screen()[0] and x.status().strip() != "", x.status().strip())
for _ in range(3):  # a key right after start-up can be missed: retry
    x.key("ctrl+w"); settle(1.5)
    if x.cols() == 80:
        break
check("80 columns for the loading-screen check", x.cols() == 80)

# ------------------------------------------------------------------ loading screen (Help > About)
menu(5, 1); settle(1.2)
rows = x.screen()
ty = find_row(TITLE, rows)
check("loading screen title '%s'" % TITLE, ty == 8, "row %d" % ty)
check("'Published by retroCombs Media, LLC'", find_row("Published by retroCombs Media, LLC", rows) > 0)
check("'Copyright (C) 2027 retroCombs Media, LLC - MIT License'", find_row("Copyright (C) 2027 retroCombs Media, LLC - MIT License", rows) > 0)
check("'Press any key...' prompt", find_row("Press any key...", rows) > 0)
r8 = raw(8)
c8 = x.colours(8)
blocks = [i for i in range(80) if r8[i] == 0x09]
tx = rows[8].index(TITLE)
left = [i for i in blocks if i < tx]
right = [i for i in blocks if i > tx]
lc = [c8[i] & 15 for i in left]
rc = [c8[i] & 15 for i in right]
rainbow = [2, 8, 7, 5, 14, 4]
check("left strip: red orange yellow green light blue purple (4 wide each)", lc == sum([[c] * 4 for c in rainbow], []), lc)
check("right strip mirrors the left (balanced)", rc == lc[::-1], rc)
gap_l = tx - (max(left) + 1)
gap_r = min(right) - (tx + len(TITLE))
check("strips balanced around the title (same gap and width)", gap_l == gap_r and len(left) == len(right), "gaps %d/%d" % (gap_l, gap_r))
check("strips on 3 rows (7-9)", all(raw(y).count(0x09) == 48 for y in (7, 8, 9)))
x.shot(os.path.join(OUT, "v1-01-loading-screen-80col.png"))
x.key("space"); settle(0.8)
check("About page after the loading screen", find_row("A Markdown editor for the MEGA65.") > 0)
x.key("space"); settle(1.0)
check("back to the editor", "File" in x.screen()[0], x.status().strip())

# ------------------------------------------------------------------ status bar: RTC date + clock
x.type("Hello status bar\n"); settle(1.5)
st = x.status()
b = rtc()
months = "JAN FEB MAR APR MAY JUN JUL AUG SEP OCT NOV DEC".split()
mon = months[int("%x" % b[4]) - 1]
date = "%02x-%s-20%02x" % (b[3], mon, b[5])
check("status bar shows the RTC date", date in st, "%s | %s" % (date, st.strip()))
clk = "%02x:%02x" % (b[2] & 0x3F, b[1])
clk_prev = "%02x:%02x" % (b[2] & 0x3F, (b[1] - 1) if (b[1] & 15) else b[1])
check("status bar shows the RTC clock HH:MM", clk in st or clk_prev in st, clk)
check("status bar: file + unsaved marker, Ln/Col, words, chars, AS", all(t in st for t in ("NOTES.MD*", "Ln 2 Col 1", "words", "chars", " AS ")), st.strip())
x.shot(os.path.join(OUT, "v1-02-status-bar-80col.png"))

# ------------------------------------------------------------------ Preferences screen
prefs_open()
rows = x.screen()
check("Preferences screen lists every setting", all(find_row(t, rows) > 0 for t in (
    "Editor theme", "Preview theme", "Line endings", "Autosave", "Autosave every", "SID sounds",
    "Loading screen", "Status: date", "Status: clock", "Status: counts", "Status: line/col",
    "Status: filename", "Status: autosave", "Save preferences")))
check("defaults: Classic MEGA65 Blue, LF, autosave On 5 min, sounds On (v1.01), loading screen On",
      "Classic MEGA65 Blue" in rows[find_row("Editor theme", rows)] and "LF" in rows[find_row("Line endings", rows)]
      and "5 min" in rows[find_row("Autosave every", rows)] and "On" in rows[find_row("SID sounds", rows)]
      and "On" in rows[find_row("Loading screen", rows)])
x.shot(os.path.join(OUT, "v1-03-preferences.png"))
x.key("Escape"); settle(1)

# ------------------------------------------------------------------ editor themes
themes = [("Classic MEGA65 Blue", 6, 1), ("Dark Charcoal", 0, 15), ("Retro Amber", 0, 8), ("Retro Green", 0, 5)]
for i in range(1, 5):
    prefs_change(0, 1)
    name, bg, tx_ = themes[i % 4]
    c = x.colours(2)
    check("theme %s: background $D021=%d, text colour %d" % (name, bg, tx_),
          vic(0x21) & 15 == bg and vic(0x20) & 15 == bg and (c[0] & 15) == tx_ and u8("prefs", P_THEME) == i % 4,
          "D021=%d text=%d" % (vic(0x21) & 15, c[0] & 15))
    if i < 4:
        x.shot(os.path.join(OUT, "v1-04-theme-%d-%s.png" % (i % 4, name.replace(" ", "-").lower())))
check("menu bar keeps the MEGA65 start-screen stripes", [x.colours(0)[i] & 15 for i in range(58, 64)] == rainbow)

# ------------------------------------------------------------------ preview themes
prefs_change(1, 3)  # Retro Green preview
check("preview theme set independently (editor Blue, preview Retro Green)", u8("prefs", P_THEME) == 0 and u8("prefs", P_PTHEME) == 3)
x.key("ctrl+u"); settle(1.5)
check("Preview uses the preview theme (black bg, green text)", vic(0x21) & 15 == 0 and u8("th_text") == 5, "D021=%d" % (vic(0x21) & 15))
x.shot(os.path.join(OUT, "v1-05-preview-theme-green.png"))
x.key("Escape"); settle(1.2)
check("back in the editor theme after Preview (blue)", vic(0x21) & 15 == 6 and u8("th_text") == 1)
prefs_change(1, 1)  # wraps back to Blue
check("preview theme back to Classic MEGA65 Blue", u8("prefs", P_PTHEME) == 0)

# ------------------------------------------------------------------ status bar toggles
toggles = [(7, P_DATE, lambda s: date not in s, "date"),
           (8, P_CLOCK, lambda s: s.rstrip()[-5:-2] != clk[:3] and ":" not in s.rstrip()[-6:], "clock"),
           (9, P_COUNTS, lambda s: "words" not in s and "chars" not in s, "counts"),
           (10, P_POS, lambda s: "Ln " not in s and "Col " not in s, "line/col"),
           (11, P_FILE, lambda s: "NOTES.MD" not in s, "file name"),
           (12, P_ASI, lambda s: " AS " not in s, "autosave indicator")]
for item, off, gone, name in toggles:
    prefs_change(item, 1)
    settle(1.0)
    s_off = x.status()
    ok_off = u8("prefs", off) == 0 and gone(s_off)
    prefs_change(item, 1)
    settle(1.0)
    s_on = x.status()
    check("status toggle %s: Off hides it, On shows it again" % name, ok_off and u8("prefs", off) == 1 and not gone(s_on), "off:'%s'" % s_off.strip())

# ------------------------------------------------------------------ SID sounds
# SID registers are write-only (Xemu reads them back as $FF), so sound()
# counts the sounds it plays in snd_n.
# v1.01: sounds are On by default
check("SID sounds On by default", u8("prefs", P_SOUND) == 1)
n1 = u8("snd_n")
x.type("www"); settle(0.5)
check("sounds On: a typing tick per key on SID 1", (u8("snd_n") - n1) & 255 == 3, "snd_n %d -> %d" % (n1, u8("snd_n")))
prefs_change(5, 1)
check("SID sounds Off in Prefs", u8("prefs", P_SOUND) == 0)
n0 = u8("snd_n")
x.type("qq"); settle(0.5)
check("sounds Off: silent while typing (no SID writes)", u8("snd_n") == n0, "snd_n %d -> %d" % (n0, u8("snd_n")))
ok, info = pc_ok()
check("still running after the sounds", ok and "File" in x.screen()[0], info)
prefs_change(5, 1)
check("SID sounds On again", u8("prefs", P_SOUND) == 1)

# ------------------------------------------------------------------ New + unsaved prompt
menu(0, 0)
check("New on unsaved text asks Save/Discard/Cancel", "UNSAVED" in x.status() and "[S]AVE" in x.status(), x.status().strip())
x.shot(os.path.join(OUT, "v1-06-unsaved-prompt.png"))
before = doc()
x.key("c"); settle(1)
check("Cancel keeps the text", doc() == before and u8("dirty") == 1)
menu(0, 0)
x.key("d"); settle(1.2)
check("Discard + New gives an empty UNTITLED.MD", doc() == "" and cname() == "UNTITLED.MD" and "NEW DOCUMENT" in x.status(), x.status().strip())

# ------------------------------------------------------------------ LF save to floppy (Save as, new name)
x.type("Line one\nLine two\n"); settle(1)
menu(0, 3)
x.key("f"); settle(6)
check("Save as lists the floppy (v1.02 window)", find_row("FLOPPY (UNIT 8)") == FW_Y + 1 and find_row("MEGA-MARKDOWN") > 0)
x.key("n"); settle(0.5)
for _ in range(12):
    x.key("BackSpace", gap=0.08)
x.type("LF.MD"); x.key("Return"); settle(8)
check("Save as LF.MD to floppy (LF line endings)", "SAVED TO FLOPPY" in x.status() and cname() == "LF.MD", x.status().strip())

# ------------------------------------------------------------------ CRLF save to floppy
prefs_change(2, 1)
check("line endings CRLF in Prefs", u8("prefs", P_CRLF) == 1)
menu(0, 3)
x.key("f"); settle(6)
x.key("n"); settle(0.5)
for _ in range(12):
    x.key("BackSpace", gap=0.08)
x.type("CRLF.MD"); x.key("Return"); settle(8)
check("Save as CRLF.MD to floppy (CRLF line endings)", "SAVED TO FLOPPY" in x.status() and cname() == "CRLF.MD", x.status().strip())

# ------------------------------------------------------------------ Open: unsaved prompt + floppy browser
x.type("x"); settle(0.5)
menu(0, 1)
check("Open on unsaved text asks first", "UNSAVED" in x.status(), x.status().strip())
x.key("c"); settle(0.8)
check("Cancel on Open keeps the text", doc().endswith("x") and u8("dirty") == 1)
menu(0, 1)
x.key("d"); settle(0.8)
x.key("f"); settle(6)
rows = x.screen()
names = fw_names(rows)
check("floppy browser lists the D81 directory", "LF.MD" in names and "CRLF.MD" in names and "MEGA-MARKDOWN" in names, names)
r_md = find_row("CRLF.MD", rows)
r_prg = find_row("MEGA-MARKDOWN", rows)
FX = fw_x()
check(".md files highlighted", (x.colours(r_md)[FX + 2] & 15) == u8("th_head") and (x.colours(r_prg)[FX + 2] & 15) == u8("th_text"),
      "md=%d prg=%d" % (x.colours(r_md)[FX + 2] & 15, x.colours(r_prg)[FX + 2] & 15))
x.shot(os.path.join(OUT, "v1-07-file-browser-floppy.png"))
sel_row = [i for i in range(FW_Y + 2, FW_Y + 15) if raw(i)[FX + 2] & 0x80]
for _ in range(r_md - (sel_row[0] if sel_row else FW_Y + 2)):
    x.key("Down"); settle(0.15)
x.key("Return"); settle(9)
d = doc()
check("Open CRLF.MD from floppy: CR dropped on load (normalized to LF)", d == "Line one\nLine two\n" and "\r" not in d, repr(d))
check("file name now CRLF.MD, saved", cname() == "CRLF.MD" and u8("dirty") == 0)

# ------------------------------------------------------------------ SD browser + CRLF SD save
menu(0, 1)
x.key("s"); settle(2)
rows = x.screen()
check("SD browser lists NOTES.MD", find_row("SD CARD", rows) == FW_Y + 1 and "NOTES.MD" in fw_names(rows), [r.strip() for r in rows[3:8]])
x.shot(os.path.join(OUT, "v1-08-file-browser-sd.png"))
r_n = find_row("NOTES.MD", rows)
FX = fw_x()
sel_row = [i for i in range(FW_Y + 2, FW_Y + 15) if raw(i)[FX + 2] & 0x80]
for _ in range(r_n - (sel_row[0] if sel_row else FW_Y + 2)):
    x.key("Down"); settle(0.15)
x.key("Return"); settle(3)
check("Open NOTES.MD from SD", "LOADED FROM SD" in x.status() and u8("cur_dev") == 1 and cname() == "NOTES.MD", x.status().strip())
sd_doc = doc()
menu(0, 2); settle(3)
check("File > Save writes it back to SD (CRLF on)", "SAVED TO SD" in x.status(), x.status().strip())
prefs_change(2, 1)
check("line endings back to LF", u8("prefs", P_CRLF) == 0)

# ------------------------------------------------------------------ prefs save (MM.CFG) with Retro Amber + 1 min autosave
prefs_change(0, 2)            # Retro Amber
prefs_change(4, 4, "Left")    # 5 -> 1 minute
check("autosave interval 1 min", u8("prefs", P_ASMIN) == 1)
prefs_change(13, 1)           # v1.02: Line numbers On, saved in MM.CFG
check("Line numbers On in Prefs", u8("prefs", P_LNUM) == 1 and u8("gut") == 5)
prefs_open()
for _ in range(14):   # v1.02: Line numbers is item 13, Save item 14
    x.key("Down"); settle(0.1)
x.key("Return"); settle(7)
st = x.status()
if not st.strip():
    x.shot(os.path.join(OUT, "debug-prefs-save.png"))
    try:
        x.sock.close()
    except Exception:
        pass
    try:
        x.connect(); print("DEBUG reconnect regs", x.regs(), "status", repr(x.status()))
    except Exception as e:
        print("DEBUG reconnect failed", e)
    subprocess.run("grep -v HDOS /tmp/mm-xemu.log | tail -8", shell=True)
    st = x.status()
# v1.01: the result shows on the Preferences window's hint row
scr = "".join(x.screen())
check("Save preferences writes MM.CFG to floppy (message in the Prefs window)", "SAVED (MM.CFG)" in scr or "00," in scr, "%r poll=%s" % (st.strip(), x.proc.poll()))
x.key("space"); settle(0.5)
x.key("Escape"); settle(1)

# ------------------------------------------------------------------ autosave to Attic RAM
menu(0, 0)
if "UNSAVED" in x.status():
    x.key("d"); settle(1)
x.type("Autosave me please.\nSecond line.\n"); settle(1)
as_doc = doc()
t0 = time.time()
hdr = b""
while time.time() - t0 < 170:
    hdr = x.peek(0x8000000, 9)
    if hdr[:4] == b"MMR1" and hdr[8] == 1:
        break
    time.sleep(5)
check("autosave wrote the recovery copy to Attic RAM", hdr[:4] == b"MMR1" and hdr[8] == 1, "%s after %ds" % (hdr.hex(), time.time() - t0))
L = struct.unpack("<I", hdr[4:8])[0] if len(hdr) >= 8 else 0
check("recovery copy matches the text", x.peek(0x8000100, L).decode("latin-1") == as_doc, "L=%d" % L)
settle(1.5)
st = x.status()
check("status bar autosave indicator shows the time (AS HH:MM)", " AS " in st and st[st.index(" AS ") + 6] == ":", st.strip())
x.shot(os.path.join(OUT, "v1-09-autosave-indicator-amber.png"))

# ------------------------------------------------------------------ Quit prompt: Cancel
x.key("Escape"); settle(0.8)
check("Quit on unsaved text asks first", "UNSAVED" in x.status(), x.status().strip())
x.key("c"); settle(0.8)
ok, info = pc_ok()
check("Cancel on Quit keeps editing", "File" in x.screen()[0] and doc() == as_doc, info)

# ------------------------------------------------------------------ "crash": hard reset, DLOAD + RUN, recovery
x.mon("!"); time.sleep(10)
x.type('dload"mega-markdown"\n'); time.sleep(12)
x.type("run\n")
seen = False
t0 = time.time()
while time.time() - t0 < 25:
    if find_row("Press any key...") > 0:
        seen = True
        break
    time.sleep(0.3)
rows = x.screen()
check("start-up loading screen after DLOAD + RUN", seen and find_row(TITLE, rows) > 0 and find_row("Published by retroCombs Media, LLC", rows) > 0)
x.shot(os.path.join(OUT, "v1-10-startup-loading-screen-40col.png"))
x.key("space"); settle(2)
st = x.status()
check("recovery offered on the next start", "RECOVER" in st, st.strip())
x.shot(os.path.join(OUT, "v1-11-recovery-prompt.png"))
x.key("y"); settle(1.5)
check("recovered text matches the autosave", doc() == as_doc and u8("dirty") == 1, repr(doc()[:40]))
check("MM.CFG loaded at start-up (Retro Amber, 1 min)", u8("prefs", P_THEME) == 2 and u8("prefs", P_ASMIN) == 1 and vic(0x21) & 15 == 0)
check("MM.CFG keeps Line numbers On across a restart (v1.02)", u8("prefs", P_LNUM) == 1 and u8("gut") == 5, u8("prefs", P_LNUM))
prg = open(PRG, "rb").read()
end = sym["__store_end"]          # end of the unpacked store image
zend = 0x2001 + len(prg) - 2      # end of the compressed store in the PRG
mem = x.peek(0xD000, zend - 0xD000)
check("compressed store $D000-$%04X loaded intact by DLOAD (under I/O and KERNAL)" % (zend - 1), mem == prg[2 + 0xD000 - 0x2001:])


def unpack(z, size):  # tools/packstore.py stream format
    o, s_ = bytearray(), 0
    while len(o) < size:
        c = z[s_]; s_ += 1
        if c < 0x80:
            o += z[s_:s_ + c + 1]; s_ += c + 1
        else:
            off = z[s_] | z[s_ + 1] << 8; s_ += 2
            for _ in range((c & 0x7F) + 4):
                o.append(o[-off])
    return bytes(o)


img = unpack(prg[2 + sym["__hi_end"] - 0x2001 + 3:], end - 0xB800)  # v1.03: the store follows the hi code
bank1 = x.peek(0x12000, end - 0xB800)
check("store unpacked to bank 1 ($12000-$%05X)" % (0x12000 + end - 0xB800 - 1), bank1 == img)
x.key("ctrl+u"); settle(1.5)
check("Preview overlay works after DLOAD", "Autosave me please." in "".join(x.screen()))
x.key("Escape"); settle(1)
x.key("ctrl+a"); settle(1)
check("Help overlay works after DLOAD", find_row("HELP 1/3") > 0)
x.key("space"); settle(0.4); x.key("space"); settle(0.4); x.key("space"); settle(0.8)  # v1.03: 3 pages
x.key("Escape"); settle(0.8)
x.key("d"); settle(10)
c = x.cols()
scr = x.peek(0x800, c * 25)
ready = bytes([0x12, 0x05, 0x01, 0x04, 0x19, 0x2E])  # "READY." in screen codes
check("Quit + Discard returns to BASIC 65 (READY.)", ready in scr or b"READY." in scr, x.screen()[0].strip())
check("recovery copy marked clean after quitting", x.peek(0x8000008, 1)[0] == 0)
x.stop()
time.sleep(2)

# ------------------------------------------------------------------ byte-level line-ending checks on the disks
from d64 import DiskImage
files = {}
with DiskImage(D81) as img:
    for name in (b"LF.MD", b"CRLF.MD", b"MM.CFG"):
        try:
            with img.path(name).open() as f:
                files[name] = f.read()
        except Exception as e:
            files[name] = None
check("floppy LF.MD bytes use LF only", files[b"LF.MD"] == b"Line one\nLine two\n", repr(files[b"LF.MD"]))
check("floppy CRLF.MD bytes use CR LF", files[b"CRLF.MD"] == b"Line one\r\nLine two\r\n", repr(files[b"CRLF.MD"]))
cfg = files[b"MM.CFG"]
check("MM.CFG on floppy: 15 bytes (v1.02), magic $A7, theme Retro Amber, line numbers On", cfg is not None and len(cfg) == 15 and cfg[0] == 0xA7 and cfg[1] == 2 and cfg[14] == 1, repr(cfg))
tmp = "/tmp/mm-v1-notes.md"
subprocess.run(["mcopy", "-o", "-i", SD + "@@%d" % (2048 * 512), "::NOTES.MD", tmp], capture_output=True)
sdb = open(tmp, "rb").read() if os.path.exists(tmp) else b""
body = sdb.rstrip(b" ")
lone_lf = sum(1 for i, ch in enumerate(body) if ch == 10 and (i == 0 or body[i - 1] != 13))
check("SD NOTES.MD bytes use CR LF (no lone LF)", body.count(b"\r\n") == sd_doc.count("\n") and lone_lf == 0 and body.replace(b"\r\n", b"\n").decode("latin-1") == sd_doc.rstrip(" "),
      "%d CRLF, %d lone LF" % (body.count(b"\r\n"), lone_lf))

fails = [r for r in results if not r[1]]
print("\nSUMMARY: %d passed, %d failed" % (len(results) - len(fails), len(fails)))
for f in fails:
    print("  FAIL", f[0], f[2])
sys.exit(1 if fails else 0)
