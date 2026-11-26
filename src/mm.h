/*
 * MEGA#Markdown v1.0 - shared declarations.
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

#define MM_VERSION "1.0-s1"

/* ---- Memory layout (chip RAM banks 4-5; the User's Guide memory chapter
 * says a program that does not use the BASIC bitmap graphics system may use
 * all of banks 4 and 5) ---------------------------------------------------
 *   $40000-$53FFF  text gap buffer (80 KB)
 *   $54000-$55FFF  undo operation records
 *   $56000-$5BFFF  undo text (24 KB)
 *   $5C000-$5EFFF  clipboard (12 KB)
 *   $5F000-$5F7FF  ASCII font
 *   $5F800-$5FFFF  heading outline table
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
#define TEXT_ROWS  24

#define FILE_NAME "NOTES.MD"
#define TAB_WIDTH 4

/* Classic MEGA65 blue theme (C64/MEGA65 palette indexes) */
#define COL_BG 6
#define COL_TEXT 1
#define COL_STATUS 15
#define COL_SEL 7      /* selection: yellow, reversed */
#define COL_HEAD 13    /* outline / prompt accent: light green */

/* ---- sys.s ------------------------------------------------------------ */
extern const uint8_t font_data[1024];
uint16_t hyppo_writefile(void);
uint8_t hyppo_geterror(void);
uint8_t sd_open(const char *name);
uint16_t hyppo_readfile(void);
void kernal_setbnk00(void);
void irq_off(void);
void kernal_enter(void);
void kernal_leave(void);
void system_reset(void);

/* ---- buffer.c ---------------------------------------------------------- */
extern uint32_t gs, ge;          /* gap start (== cursor), gap end */
extern uint16_t cur_line;        /* 1 + newlines before the cursor */
extern uint8_t dirty;
extern uint8_t scratch[512];
uint32_t text_len(void);
uint8_t char_at(uint32_t p);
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

/* ---- keys ---------------------------------------------------------------*/
uint8_t get_key(void);
uint8_t wait_key(void);
void flush_keys(void);

/* ---- io.c -------------------------------------------------------------- */
void floppy_save(void);
void floppy_load(void);
void sd_save(void);
void sd_load(void);
void after_load(void);           /* editor.c: reset view/undo after a load */

/* ---- editor.c ------------------------------------------------------------ */
extern uint32_t top;
extern uint32_t mark;
#endif
