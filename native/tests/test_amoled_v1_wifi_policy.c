#include "amoled_v1_wifi_policy.h"
#include <assert.h>

/* The exact firmware map is expanded here with stand-ins for LVGL icons. */
#define LV_SYMBOL_BACKSPACE "<backspace>"
#define LV_SYMBOL_LEFT "<left>"
#define LV_SYMBOL_RIGHT "<right>"
#define LV_SYMBOL_OK "<ok>"
#define LV_BUTTONMATRIX_CTRL_NO_REPEAT 0x10
#include "amoled_v1_wifi_keyboard.h"

#define KEY_LABEL(label, ctrl) label,
#define KEY_NEWLINE "\n",
static const char *const symbols[] = {
    MEDVE_V1_WIFI_SYMBOL_KEYS(KEY_LABEL, KEY_NEWLINE) ""
};
#undef KEY_LABEL
#undef KEY_NEWLINE
#define KEY_CONTROL(label, ctrl) ctrl,
static const unsigned controls[] = {
    MEDVE_V1_WIFI_SYMBOL_KEYS(KEY_CONTROL, )
};
#undef KEY_CONTROL

static void check_keyboard(void)
{
    bool seen[127] = {0};
    size_t index = 0;
    unsigned width = 0;
    for (size_t i = 0; *symbols[i]; ++i) {
        if (!strcmp(symbols[i], "\n")) {
            assert(width > 0 && width <= 12);
            width = 0;
            continue;
        }
        assert(index < sizeof(controls) / sizeof(controls[0]));
        width += controls[index++] & 0x0f;
        if (strlen(symbols[i]) == 1) {
            unsigned char ch = (unsigned char)symbols[i][0];
            assert(ch >= 32 && ch < 127);
            assert(!seen[ch]);
            seen[ch] = true;
        }
    }
    assert(width > 0 && width <= 12);
    assert(index == sizeof(controls) / sizeof(controls[0]));
    for (unsigned i = 32; i < 127; ++i) {
        if ((i >= 'A' && i <= 'Z') || (i >= 'a' && i <= 'z')) continue;
        assert(seen[i]);
        char password[] = "example!";
        password[7] = (char)i;
        assert(medve_v1_wifi_input_valid("Keenetic-01_home", password));
    }
}

int main(void)
{
    check_keyboard();
    assert(!medve_v1_wifi_input_valid(NULL, "password"));
    assert(!medve_v1_wifi_input_valid("wifi", NULL));
    assert(!medve_v1_wifi_input_valid("", "password"));
    assert(!medve_v1_wifi_input_valid("wifi\n", "password"));
    assert(!medve_v1_wifi_input_valid("wifi", "1234567"));
    assert(!medve_v1_wifi_input_valid("wifi", "1234567\n"));
    assert(!medve_v1_wifi_input_valid("wifi", "1234567\x80"));
    assert(medve_v1_wifi_input_valid("wifi", "12 4!6&8"));

    char ssid[34], key[65];
    memset(ssid, 's', sizeof(ssid)); ssid[32] = 0;
    memset(key, 'k', sizeof(key)); key[63] = 0;
    assert(medve_v1_wifi_input_valid(ssid, key));
    key[63] = 'k'; key[64] = 0;
    assert(!medve_v1_wifi_input_valid(ssid, key));
    ssid[32] = 's'; ssid[33] = 0;
    assert(!medve_v1_wifi_input_valid(ssid, "12345678"));
    assert(medve_v1_wifi_input_valid("\xc3\xa4", "12345678"));

    medve_v1_wifi_wipe(key, sizeof(key));
    for (size_t i = 0; i < sizeof(key); ++i) assert(!key[i]);

    assert(medve_v1_wifi_next(0) == WIFI_WAIT);
    assert(medve_v1_wifi_next(CMD_START | EVT_STOP) == WIFI_WAIT);
    assert(medve_v1_wifi_next(EVT_IP) == WIFI_CHECK_IP);
    assert(medve_v1_wifi_next(EVT_IP | EVT_DOWN) == WIFI_LINK_LOST);
    assert(medve_v1_wifi_next(EVT_IP | EVT_DOWN | CMD_STOP) == WIFI_CANCELLED);
}
