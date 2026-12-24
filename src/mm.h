/*
 * MEGA#Markdown v1.05 - shared declarations.
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#ifndef MM_H
#define MM_H
#include <stdint.h>
#include <string.h>
#include <mega65/memory.h>

#undef POKE
#undef PEEK
#define POKE(a, v) (*(volatile uint8_t *)(a) = (uint8_t)(v))
#define PEEK(a) (*(volatile uint8_t *)(a))

#define MM_VERSION "0.7 Beta"
/* v1.03 (Tier 1): screen row offsets, row_off[y] = y * cols, filled by
 * set_mode(), so no row address needs a software multiply. */
extern uint16_t row_off[25];

/* ---- Memory layout (chip RAM banks 4-5; the User's Guide memory chapter
 * says a program that does not use the BASIC bitmap graphics system may use
 * all of banks 4 and 5) ---------------------------------------------------
 *   $40000-$53FFF  text gap buffer (80 KB)
 *   $54000-$55FFF  undo operation records
 *   $56000-$5BFFF  undo text (24 KB)
 *   $5C000-$5EFFF  clipboard (12 KB)
 *   $5F000-$5F7FF  ASCII font
 *   $5F800-$5F9DF  heading outline table
 *   $5FB00-$5FB0F  sprite pointer list (16-bit pointers, SPRPTR16)
 *   $5FC00-$5FFFF  sprite data (mouse pointer, menu highlight bar)
 * Screen RAM $0800 (bank 0), colour RAM $FF80000.                        */
#define BUF_BASE   0x40000UL
#define BUF_SIZE   0x14000UL
#define UNDO_OPS   0x54000UL
#define UNDO_OPS_SIZE 0x2000UL
#define UNDO_DATA  0x56000UL
#define UNDO_DATA_SIZE 0x6000UL
#define CLIP_BASE  0x5C000UL
#define CLIP_SIZE  0x3000UL
#define FONT_ADDR  0x5F000UL
#define HEAD_BASE  0x5F800UL   /* heading outline table (5 bytes each) */
#define SCREEN     ((uint8_t *)0x0800)
#define COLRAM     0xFF80000UL
#define END_POS    0xFFFFFFFFUL
#define NO_MARK    0xFFFFFFFFUL
/* Screen: menu bar on row 0, text on rows 1-23, status bar on row 24. */
#define TEXT_TOP   1
#define TEXT_ROWS  23
#define STATUS_ROW 24
#define SPR_PTRS   0x5FB00UL
#define SPR_DATA   0x5FC00UL   /* sprite 0: mouse pointer (64 bytes) */
#define SPR_BAR    0x5FC40UL   /* sprites 1-3: highlight bar, 192 bytes each */

/* Code placed in $A000-$CFFF (RAM while we run; see ld/link.ld). Nothing
 * here may run while the KERNAL ROM is mapped in (io.c, kernal_enter). */
#define HI_CODE _Pragma("clang section text=\".hitext\" rodata=\".hirodata\"")

/* Commands that only come from the menus (no key produces them). */
#define CMD_H1     0xE0
#define CMD_H2     0xE1
#define CMD_H3     0xE2
#define CMD_BOLD   0xE3
#define CMD_ITAL   0xE4
#define CMD_CODE   0xE5
#define CMD_BLOCK  0xE6
#define CMD_BULLET 0xE7
#define CMD_NUM    0xE8
#define CMD_QUOTE  0xE9
#define CMD_LINK   0xEA
#define CMD_IMAGE  0xEB
#define CMD_PREFS  0xEC
#define CMD_ABOUT  0xED
#define CMD_NEW    0xEE
#define CMD_OPEN   0xEF
#define CMD_FIRST  0xE0
#define CMD_LAST   0xEF
#define CMD_SAVE   0xDC
#define CMD_SAVEAS 0xDD
#define CMD_THEME  0xDE
#define CMD_HR     0xDF   /* v1.03: Format > Horizontal rule */
#define CMD_TASK   0xDB   /* v1.04: Format > Task item (add / tick / untick) */

/* Custom glyphs in the font's control-code slots (tools/mkfont.py). */
#define G_MEGA   0x01
#define G_HLINE  0x02
#define G_VLINE  0x03
#define G_TL     0x04
#define G_TR     0x05
#define G_BL     0x06
#define G_BR     0x07
#define G_BULLET 0x08
#define G_BLOCK  0x09
#define G_QBAR   0x0A
#define G_DASH   0x0B
/* v1.04 task boxes: reversed copies (video_init) of existing glyphs */
#define G_BOX    (G_BULLET | 0x80)  /* $88: box with a round hole = [ ] */
#define G_BOXX   ((uint8_t)('x' | 0x80)) /* $F8: box with an x = [x] */

#define FILE_NAME "NOTES.MD"
#define TAB_WIDTH 4

/* Theme colours (C64/MEGA65 palette indexes), set by apply_theme().
 * Theme 0 = Classic MEGA65 Blue (the default). */
extern uint8_t th_bg, th_text, th_status, th_head, th_menu;
#define COL_BG th_bg
#define COL_TEXT th_text
#define COL_STATUS th_status
#define COL_SEL 7      /* selection: yellow, reversed */
#define COL_HEAD th_head  /* outline / prompt accent */
#define COL_MENU th_menu  /* menu bar (reversed) */
#define COL_BAR  7     /* sprite highlight bar: yellow */
#define NTHEMES 4
void apply_theme(uint8_t t);
void ctrl_move(uint8_t k, uint8_t back); /* MEGA+cursor: word / document jumps */
void ctrl_move_ov(uint8_t k, uint8_t back); /* format.c (overlay) */
void store_unpack(void);  /* sys.s: unpack the ZX0 store into bank 1 (v1.04) */

/* ---- Overlays (ld/link.ld, editor.c ovl_load) --------------------------
 * The PRG carries a store at $B800-$F6FF; main() copies it to bank 1
 * $12000+ and overlays are DMA-copied into the window $B800-$CFFF. The
 * store image may run past $FFFF (v1.03: four overlays), so the overlays
 * are found by their offset in it (__ov?_off, ld/link.ld). */
#define STORE_VMA  0xB800U
#define OV_VMA     0xB9D0U    /* overlay run address; $B800-$B9CF is resident hi code */
#define STORE_BANK 0x12000UL
#define STORE_PHYS(sym) (STORE_BANK + ((uint16_t)(sym) - STORE_VMA))
#define STORE_OFF(off) (STORE_BANK + (uint16_t)(off))
#define OV_PREVIEW 0
#define OV_UI      1
#define OV_X       2   /* file browser */
#define OV_M       3   /* v1.03: drop-down menus, Format, MEGA+cursor jumps */
#define OV_D       4   /* F011 D81 load/save */
uint8_t menu_ov(uint8_t m, uint8_t by_mouse);
extern uint8_t mark_mode;   /* v1.03: 1 = selection from Mark (MEGA+K): cursor keys extend it */
void ovl_load(uint8_t id);
#define HYPPO_PAGE 0x1E00U    /* page for Hyppo setname / readdir (bottom 32 KB) */
#define FLIST      0x19000UL   /* file browser list: 128 x 32 bytes, bank 1 */
#define RECOVER_HDR 0x8000000UL /* Attic RAM: crash-recovery header */
#define RECOVER_TXT 0x8000100UL /* Attic RAM: crash-recovery text copy */

/* ---- Preferences (MM.CFG) ----------------------------------------------- */
typedef struct {
    uint8_t magic;     /* PREFS_MAGIC */
    uint8_t theme, ptheme, crlf, autosave, as_min, sound, splash;
    uint8_t st_date, st_clock, st_counts, st_pos, st_file, st_as;
    uint8_t lnum;      /* v1.02: line numbers gutter (0 = Off) */
} prefs_t;
#define PREFS_MAGIC 0xA7
extern prefs_t prefs;
/* v1.02 line numbers: gutter width (0 or GUTTER) and text width (cols -
 * gut), set by redraw() from prefs.lnum; next_row() wraps at tw. */
#define GUTTER 5
extern uint8_t gut, tw;
extern char cur_name[17];       /* current file name */
extern uint8_t cur_dev;         /* 0 = none yet, 8 = floppy, 1 = SD */
extern uint8_t as_flag;         /* 1 = autosaved since last edit */
void sound(uint8_t kind);       /* 0 click, 1 tick, 2 chime */
uint8_t rtc_bcd(uint8_t reg);   /* reg 0 sec .. 5 year (BCD) */
void autosave_tick(void);
void recover_mark_clean(void);
uint8_t floppy_dir(void);       /* io.c: names into FLIST, returns count */
uint8_t d81_dir(void);         /* F011 fallback when KERNAL device 8 is absent */
void d81_load(void);
void d81_save(void);
uint8_t d81_present(void);     /* 1 when the F011 can read the mounted D81 */
void buf_reset(void);
uint8_t io_load_block(uint8_t *b, uint16_t n);
void io_finish_load(void);
void prefs_save(void);          /* io.c: MM.CFG on floppy */
void prefs_load(void);
uint8_t ask_unsaved(void);      /* ui: 1 = go ahead, 0 = cancel */
uint8_t ask_quit_confirm(void); /* MEGA+Q / File > Quit: 1 = leave, 0 = stay */
void draw_status(void);
uint8_t sd_opendir(void);
uint8_t sd_readdir(uint8_t fd);
void sd_closedir(uint8_t fd);
/* overlay entry points */
uint8_t preview_ov(uint8_t resume); /* 1 = open Preferences, then resume */
void help_ov(uint8_t about);
void splash_ov(uint8_t wait);
void prefs_ov(uint8_t over_preview);
uint8_t files_ov(uint8_t save_as);
uint8_t unsaved_ov(void);
uint8_t quit_confirm_ov(void);
uint8_t recover_ov(void);
/* MEGA65 start-screen stripe colours */
#define C_RED 2
#define C_ORANGE 8
#define C_YELLOW 7
#define C_GREEN 5
#define C_LBLUE 14
#define C_PURPLE 4

/* ---- sys.s ------------------------------------------------------------ */
extern const uint8_t font_data[1024];
uint16_t hyppo_writefile(void);
uint8_t hyppo_geterror(void);
uint8_t hyppo_mkfile(void);
uint8_t sd_open(const char *name);
uint16_t hyppo_readfile(void);
void kernal_setbnk00(void);
void irq_off(void);
void kernal_enter(void);
extern uint8_t rom_d030;       /* $D030 value kernal_leave wants, ROM bits clear */
void kernal_leave(void);
void editor_vic_fix(void);     /* rewrite editor VIC-IV pointers via 28-bit I/O */
void map_clear(void);          /* clear the 45GS02 MAP and leave IRQs off */
void boot_save(void);
void basic_leave(void);
void basic_exit(void);

/* ---- buffer.c ---------------------------------------------------------- */
extern uint32_t gs, ge;          /* gap start (== cursor), gap end */
extern uint16_t cur_line;        /* 1 + newlines before the cursor */
extern uint8_t dirty;
extern uint8_t scratch[512];
uint32_t text_len(void);
uint8_t char_at(uint32_t p);
uint16_t nl_before_gap(uint32_t from); /* line ends in [from, gs) */
void gap_to(uint32_t p);
void cache_flush(void);
uint8_t buf_insert_far(uint32_t pos, uint32_t src, uint32_t len);
void buf_delete(uint32_t pos, uint32_t len);
void buf_read(uint32_t pos, uint8_t *dst, uint16_t n);
void buf_reset(void);
uint32_t line_start(uint32_t p);
uint32_t line_end(uint32_t p);
uint32_t pos_of_line(uint16_t line);
/* word count (background) */
extern uint32_t wc_words;
extern uint8_t wc_ready;
void wc_invalidate(void);
uint8_t wc_step(void);

/* ---- undo.c ------------------------------------------------------------ */
void undo_clear(void);
void undo_group(void);           /* the next recorded op starts a new step */
void undo_break(void);           /* stop typing coalescing */
uint8_t edit_insert(uint32_t pos, uint32_t src, uint32_t len);
uint8_t edit_insert_char(uint8_t c);
uint8_t edit_insert_char_join(uint8_t c);
void edit_delete(uint32_t pos, uint32_t len);
uint8_t undo_do(void);
uint8_t redo_do(void);
uint8_t undo_steps(void);
uint8_t redo_steps(void);

/* ---- video.c ----------------------------------------------------------- */
extern uint8_t cols;
extern char msg[48];
void set_mode(uint8_t c);
void video_init(void);
void set_msg(const char *s);
void draw_text_at(uint8_t x, uint8_t y, const char *s, uint8_t inv);
void clear_rows(uint8_t from, uint8_t to);
void row_colour(uint8_t y, uint8_t col);
void status_line(const char *s);
char *put_str(char *d, const char *s);
char *put_u32(char *d, uint32_t v);
char *put_hex(char *d, uint8_t v);

void spr_setup(void);
void spr_bar(uint8_t x, uint8_t y, uint8_t w);   /* w = 0 hides it */
void spr_pointer(uint16_t x, uint16_t y, uint8_t on);

/* ---- keys ---------------------------------------------------------------*/
/* get_key() keeps the modifiers held during the event (MODKEY, $D60A
 * bits 0-6, MEGA65 User's Guide keyboard appendix): bit 0/1 SHIFT left/
 * right, bit 2 CTRL, bit 3 MEGA. */
extern uint8_t key_mod;
uint8_t get_key(void);
uint8_t wait_key(void);
void flush_keys(void);

/* ---- io.c -------------------------------------------------------------- */
void floppy_save(void);
void floppy_load(void);
void save_document(void);        /* Save, or Save As when no drive is chosen yet */
void sd_save(void);
void sd_load(void);
void after_load(void);           /* editor.c: reset view/undo after a load */

/* ---- menu.c / mouse --------------------------------------------------- */
extern uint16_t mouse_x, mouse_y;
extern uint8_t mouse_on;
uint8_t mouse_poll(void);        /* 1 = left button newly pressed */
uint8_t menu_run(uint8_t m, uint8_t by_mouse); /* returns a key / command or 0 */
uint8_t menu_at(uint8_t col);    /* menu index under a menu-bar column, 0xFF none */
void menu_bar_draw(void);
void draw_frame(uint8_t x0, uint8_t y0, uint8_t w, uint8_t h);
void win_open(uint8_t x, uint8_t y, uint8_t w, uint8_t h, const char *title);
void win_row(uint8_t x, uint8_t w, uint8_t y, const char *s, uint8_t col);
void win_inv(uint8_t x, uint8_t w, uint8_t y);
void cell(uint8_t x, uint8_t y, uint8_t ch, uint8_t col);

/* ---- format.c / preview.c ------------------------------------------------- */
void format_cmd(uint8_t c);
void format_ov(uint8_t c);
void preview(void);

/* ---- editor.c ------------------------------------------------------------ */
extern uint32_t top;
extern uint32_t mark;
void set_columns(uint8_t c);
void editor_refresh(void);       /* full redraw of the editor screen */
#endif
