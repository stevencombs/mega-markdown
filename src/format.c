/*
 * MEGA#Markdown v1.0 - Format menu: wrap the selection in Markdown, prefix
 * the selected lines, or insert a template at the cursor. Each command is
 * one undo step.
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"

static void ins(uint32_t pos, const char *t)
{
    edit_insert(pos, (uint32_t)t, strlen(t));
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
            l = (uint8_t)strlen(pre);
            ins(p, pre);
            b += l;
            if (p <= cur) cur += l;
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
    set_msg("TYPE TO REPLACE THE SELECTION");
}
