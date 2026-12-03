/*
 * MEGA#Markdown v1.04 - Format menu: wrap the selection in Markdown, prefix
 * the selected lines, or insert a template at the cursor. Each command is
 * one undo step.
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"

static void ins(uint32_t pos, const char *t)
{
    edit_insert(pos, (uint32_t)t, strlen(t));
}

/* v1.04 task item on the line starting at p: "- [ ] " / "* [x] " (also
 * "[X]", "+", indented) ticks or unticks the box, a bullet without a box
 * gets "[ ] " after it, any other line gets "- [ ] " in front. Works on a
 * copy of the line's first bytes with 8-bit indexes. Returns the number of
 * bytes inserted; t_off = where. */
static uint8_t t_off;
__attribute__((noinline)) static uint8_t task_line(uint32_t p)
{
    uint8_t w[48], i = 0, t, n;
    uint32_t L = text_len() - p;
    n = L > 46 ? 46 : (uint8_t)L;
    if (n) buf_read(p, w, n);
    w[n] = 0;
    while (i < 40 && w[i] == ' ') i++;
    t = w[i];
    t_off = 0;
    if ((t == '-' || t == '*' || t == '+') && w[i + 1] == ' ') {
        i += 2;
        t = w[i + 1];
        if (w[i] == '[' && (t == ' ' || (t | 0x20) == 'x') && w[i + 2] == ']') {
            edit_delete(p + i + 1, 1);
            ins(p + i + 1, t == ' ' ? "x" : " ");
            return 0;
        }
        t_off = i;
        ins(p + i, "[ ] ");
        return 4;
    }
    ins(p, "- [ ] ");
    return 6;
}

__attribute__((noinline)) void format_ov(uint8_t c)
{
    uint32_t a, b, p, cur = gs;
    uint8_t has = (mark != NO_MARK && mark != gs), l, num = 1;
    const char *pre = 0, *open = 0, *close = 0, *ph = 0;
    char nb[8], *e;
    if (has) {
        if (mark > text_len()) mark = text_len();
        if (mark < gs) { a = mark; b = gs; } else { a = gs; b = mark; }
    } else {
        a = b = gs;
    }
    switch (c) {
    case CMD_H1: pre = "# "; break;
    case CMD_H2: pre = "## "; break;
    case CMD_H3: pre = "### "; break;
    case CMD_BULLET: pre = "* "; break;
    case CMD_QUOTE: pre = "> "; break;
    case CMD_NUM: pre = nb; break;
    case CMD_BOLD: open = "**"; close = "**"; ph = "bold"; break;
    case CMD_ITAL: open = "*"; close = "*"; ph = "italic"; break;
    case CMD_CODE: open = "`"; close = "`"; ph = "code"; break;
    case CMD_LINK: open = "["; close = "](url)"; ph = "text"; break;
    case CMD_IMAGE: open = "!["; close = "](image)"; ph = "alt"; break;
    case CMD_HR:
        /* v1.03: "---" on a line of its own, after a blank line so it is
         * not read as a heading underline; the cursor goes below it. */
        ph = (cur != line_start(cur)) ? "\n\n---\n" : (cur > 1 && char_at(cur - 2) != '\n') ? "\n---\n" : "---\n";
        undo_group();
        mark = NO_MARK;
        ins(cur, ph);
        gap_to(cur + strlen(ph));
        return;
    case CMD_TASK: pre = ""; break;  /* v1.04: task_line() per line */
    case CMD_BLOCK:
        open = (a == line_start(a)) ? "```\n" : "\n```\n";
        close = "\n```";
        ph = "code";
        break;
    default: return;
    }
    undo_group();
    mark = NO_MARK;
    if (pre) {
        /* Prefix every line the selection touches (or the cursor's line). */
        p = line_start(a);
        for (;;) {
            if (c == CMD_NUM) {
                e = put_u32(nb, num++);
                e[0] = '.'; e[1] = ' '; e[2] = 0;
            }
            if (c == CMD_TASK) {
                l = task_line(p);
            } else {
                t_off = 0;
                l = (uint8_t)strlen(pre);
                ins(p, pre);
            }
            b += l;
            if (p + t_off <= cur) cur += l;
            p = line_end(p);
            if (p >= text_len() || p + 1 >= b) break;
            p++;
        }
        gap_to(has ? b : cur);
        return;
    }
    if (has) {
        ins(b, close);
        ins(a, open);
        gap_to(b + strlen(open) + strlen(close));
        return;
    }
    p = gs;
    ins(p, open);
    p += strlen(open);
    ins(p, ph);
    ins(p + strlen(ph), close);
    /* select the placeholder: typing replaces it */
    gap_to(p + strlen(ph));
    mark = p;
    mark_mode = 0;
    set_msg("TYPE TO REPLACE THE SELECTION");
}

/* MEGA+cursor keys (v1.02; CTRL+cursor in v1.01). With MEGA held the
 * keyboard gives $ED for cursor right and $EE for cursor down, with the
 * MEGA bit ($08) in MODKEY ($D60A/$D611, checked in Xemu); cursor left/up
 * are right SHIFT + right/down on the C65 matrix, so a SHIFT bit in
 * key_mod means left/up. back = 1: word back / top, 0: word forward /
 * bottom. */
static uint8_t is_word(uint8_t c)
{
    return (c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z') || c == '_' || c > 127;
}

void ctrl_move_ov(uint8_t k, uint8_t back)
{
    uint32_t p = gs, L = text_len();
    if (k == 0xEE) {
        p = back ? 0 : L;
    } else if (back) {
        while (p && !is_word(char_at(p - 1))) p--;
        while (p && is_word(char_at(p - 1))) p--;
    } else {
        while (p < L && is_word(char_at(p))) p++;
        while (p < L && !is_word(char_at(p))) p++;
    }
    gap_to(p);
}
