#pragma once

/* A single source for the LVGL button map and its control entries.
 * Printable punctuation is deliberately complete on this page. LVGL
 * provides the lowercase/uppercase letter pages. Rows are at most 12 units. */
#define MEDVE_V1_WIFI_SYMBOL_KEYS(KEY, ROW) \
    KEY("1", 1) KEY("2", 1) KEY("3", 1) KEY("4", 1) KEY("5", 1) \
    KEY("6", 1) KEY("7", 1) KEY("8", 1) KEY("9", 1) KEY("0", 1) \
    KEY(LV_SYMBOL_BACKSPACE, 2) ROW \
    KEY("abc", LV_BUTTONMATRIX_CTRL_NO_REPEAT | 2) \
    KEY("-", 1) KEY("_", 1) KEY(".", 1) KEY(",", 1) KEY(":", 1) \
    KEY("!", 1) KEY("?", 1) KEY("@", 1) KEY("#", 1) KEY("$", 1) ROW \
    KEY("+", 1) KEY("&", 1) KEY("/", 1) KEY("*", 1) KEY("=", 1) \
    KEY("%", 1) KEY("<", 1) KEY(">", 1) KEY("(", 1) KEY(")", 1) \
    KEY("[", 1) KEY("]", 1) ROW \
    KEY("\\", 1) KEY("{", 1) KEY("}", 1) KEY(";", 1) KEY("\"", 1) KEY("'", 1) \
    KEY("^", 1) KEY("|", 1) KEY("~", 1) KEY("`", 1) ROW \
    KEY(LV_SYMBOL_LEFT, 2) KEY(" ", 6) KEY(LV_SYMBOL_RIGHT, 2) \
    KEY(LV_SYMBOL_OK, LV_BUTTONMATRIX_CTRL_NO_REPEAT | 2)
