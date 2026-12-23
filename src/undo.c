/*
 * MEGA#Markdown v1.05 - 20-step undo / redo.
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 *
 * History is a list of operations (insert or delete, with the text they
 * inserted or removed) kept in chip RAM: records at UNDO_OPS, text at
 * UNDO_DATA. Operations are grouped into steps; one undo or redo moves a
 * whole step (a typed word, a paste, a cut, an auto-list RETURN, a whole
 * replace session...). Up to 20 steps are kept; the oldest is dropped when
 * a 21st starts or when the record/text space runs out. An edit too big
 * for the history clears it (the status bar says so).
 */
#include "mm.h"

#define MAX_STEPS 20
#define OP_DEL 0x01
#define OP_START 0x80

typedef struct {
    uint8_t flags;
    uint32_t pos;
    uint32_t len;
    uint32_t doff; /* offset of its text in UNDO_DATA */
    uint32_t cur;  /* cursor before the step (step-start ops) */
} op_t;

#define OP_SIZE ((uint16_t)sizeof(op_t))
#define MAX_OPS ((uint16_t)(UNDO_OPS_SIZE / sizeof(op_t)))

static uint16_t n_ops, upos;
static uint8_t usteps, rsteps;     /* steps before / after upos */
static uint32_t data_top;
static uint8_t new_step = 1, coalesce, suspended;
static op_t o;

static void op_get(uint16_t i) { lcopy(UNDO_OPS + (uint32_t)i * OP_SIZE, (uint32_t)&o, OP_SIZE); }
static void op_put(uint16_t i) { lcopy((uint32_t)&o, UNDO_OPS + (uint32_t)i * OP_SIZE, OP_SIZE); }

static void far_move(uint32_t src, uint32_t dst, uint32_t n)
{
    uint16_t k;
    while (n) {
        k = n > 0x8000UL ? 0x8000U : (uint16_t)n;
        lcopy(src, dst, k);
        src += k;
        dst += k;
        n -= k;
    }
}

void undo_clear(void)
{
    n_ops = upos = 0;
    usteps = rsteps = 0;
    data_top = 0;
    new_step = 1;
    coalesce = 0;
    suspended = 0;
}

void undo_group(void)
{
    new_step = 1;
    coalesce = 0;
    suspended = 0;
}

void undo_break(void) { coalesce = 0; }

uint8_t undo_steps(void) { return usteps; }
uint8_t redo_steps(void) { return rsteps; }

/* Drop the oldest step. Returns 0 if there is only one step. */
static uint8_t drop_oldest(void)
{
    uint16_t g, i;
    uint32_t delta;
    for (g = 1; g < n_ops; g++) {
        op_get(g);
        if (o.flags & OP_START) break;
    }
    if (g >= n_ops) return 0;
    delta = o.doff;
    far_move(UNDO_OPS + (uint32_t)g * OP_SIZE, UNDO_OPS, (uint32_t)(n_ops - g) * OP_SIZE);
    if (data_top > delta) far_move(UNDO_DATA + delta, UNDO_DATA, data_top - delta);
    n_ops -= g;
    upos -= g;
    data_top -= delta;
    usteps--;
    for (i = 0; i < n_ops; i++) {
        op_get(i);
        o.doff -= delta;
        op_put(i);
    }
    return 1;
}

static void record(uint8_t type, uint32_t pos, uint32_t len, uint32_t src, uint32_t cur)
{
    uint8_t start = new_step;
    if (!start && suspended) return;
    /* a new edit discards the redo steps */
    if (upos < n_ops) {
        n_ops = upos;
        rsteps = 0;
        if (upos) {
            op_get(upos - 1);
            data_top = o.doff + o.len;
        } else {
            data_top = 0;
        }
    }
    if (upos == 0) start = 1;
    for (;;) {
        if (n_ops + 1 <= MAX_OPS && data_top + len <= UNDO_DATA_SIZE &&
            !(start && usteps >= MAX_STEPS))
            break;
        if (!drop_oldest()) {
            /* only the current step is left and it still does not fit */
            undo_clear();
            if (len > UNDO_DATA_SIZE || !start) {
                suspended = 1;
                new_step = 0;
                set_msg("EDIT TOO BIG TO UNDO, HISTORY CLEARED");
                return;
            }
            start = 1;
        }
    }
    o.flags = (uint8_t)(type | (start ? OP_START : 0));
    o.pos = pos;
    o.len = len;
    o.doff = data_top;
    o.cur = cur;
    op_put(n_ops);
    far_move(src, UNDO_DATA + data_top, len);
    data_top += len;
    n_ops++;
    upos = n_ops;
    if (start) usteps++;
    new_step = 0;
}

uint8_t edit_insert(uint32_t pos, uint32_t src, uint32_t len)
{
    uint32_t cur = gs;
    if (!len) return 1;
    if (!buf_insert_far(pos, src, len)) {
        set_msg("BUFFER FULL");
        return 0;
    }
    /* the inserted text now sits just before the gap, at BUF_BASE + pos */
    record(0, pos, len, BUF_BASE + pos, cur);
    coalesce = 0;
    return 1;
}

void edit_delete(uint32_t pos, uint32_t len)
{
    uint32_t L = text_len(), cur = gs;
    if (pos > L) pos = L;
    if (len > L - pos) len = L - pos;
    if (!len) return;
    gap_to(pos + len); /* the doomed text is now at BUF_BASE + pos */
    record(OP_DEL, pos, len, BUF_BASE + pos, cur);
    buf_delete(pos, len);
    coalesce = 0;
}

/* Typing over a selection: the character joins the step that deleted the
 * selection, and the characters typed after it coalesce into that step. */
uint8_t edit_insert_char_join(uint8_t c)
{
    static uint8_t ch;
    ch = c;
    if (!edit_insert(gs, (uint32_t)&ch, 1)) return 0;
    coalesce = (c != ' ' && c != '\n');
    return 1;
}

/* Typing: consecutive characters join one step until a space (which is
 * kept with its word) or any other key. */
uint8_t edit_insert_char(uint8_t c)
{
    static uint8_t ch;
    ch = c;
    if (coalesce && !new_step && upos == n_ops && upos && !suspended) {
        op_get(upos - 1);
        if (!(o.flags & OP_DEL) && o.pos + o.len == gs && data_top + 1 <= UNDO_DATA_SIZE) {
            if (!buf_insert_far(gs, (uint32_t)&ch, 1)) {
                set_msg("BUFFER FULL");
                return 0;
            }
            o.len++;
            op_put(upos - 1);
            lcopy((uint32_t)&ch, UNDO_DATA + data_top, 1);
            data_top++;
            coalesce = (c != ' ' && c != '\n');
            return 1;
        }
    }
    undo_group();
    if (!edit_insert(gs, (uint32_t)&ch, 1)) return 0;
    coalesce = (c != ' ' && c != '\n');
    return 1;
}

uint8_t undo_do(void)
{
    if (!upos) return 0;
    for (;;) {
        op_get(--upos);
        if (o.flags & OP_DEL)
            buf_insert_far(o.pos, UNDO_DATA + o.doff, o.len);
        else
            buf_delete(o.pos, o.len);
        if (o.flags & OP_START) break;
        if (!upos) break;
    }
    gap_to(o.cur);
    usteps--;
    rsteps++;
    new_step = 1;
    coalesce = 0;
    return 1;
}

uint8_t redo_do(void)
{
    if (upos >= n_ops) return 0;
    for (;;) {
        op_get(upos++);
        if (o.flags & OP_DEL)
            buf_delete(o.pos, o.len);
        else
            buf_insert_far(o.pos, UNDO_DATA + o.doff, o.len);
        if (upos >= n_ops) break;
        op_get(upos);
        if (o.flags & OP_START) break;
    }
    usteps++;
    rsteps--;
    new_step = 1;
    coalesce = 0;
    return 1;
}
