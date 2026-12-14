#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* Raw Wi-Fi limits are bytes, not LVGL UTF-8 characters. The bench supports
 * personal WPA2 passphrases only, not open/WEP or raw hexadecimal PSKs. */
static inline bool medve_v1_wifi_input_valid(const char *ssid, const char *key)
{
    if (!ssid || !key) return false;
    size_t n = strlen(ssid), k = strlen(key);
    if (!n || n > 32 || k < 8 || k > 63) return false;
    for (size_t i = 0; i < n; ++i)
        if ((unsigned char)ssid[i] < 0x20 || ssid[i] == 0x7f) return false;
    for (size_t i = 0; i < k; ++i)
        if ((unsigned char)key[i] < 0x20 || (unsigned char)key[i] > 0x7e) return false;
    return true;
}

/* Scrub our transient copies independently of compiler dead-store removal. */
static inline void medve_v1_wifi_wipe(void *p, size_t n)
{
    volatile unsigned char *v = p;
    while (n--) *v++ = 0;
}

enum medve_v1_wifi_signal {
    CMD_START = 1u, CMD_STOP = 2u, EVT_IP = 4u, EVT_DOWN = 8u, EVT_STOP = 16u
};
enum medve_v1_wifi_next {
    WIFI_WAIT, WIFI_CANCELLED, WIFI_LINK_LOST, WIFI_CHECK_IP
};

static inline enum medve_v1_wifi_next medve_v1_wifi_next(unsigned signals)
{
    if (signals & CMD_STOP) return WIFI_CANCELLED;
    if (signals & EVT_DOWN) return WIFI_LINK_LOST;
    if (signals & EVT_IP) return WIFI_CHECK_IP;
    return WIFI_WAIT;
}
