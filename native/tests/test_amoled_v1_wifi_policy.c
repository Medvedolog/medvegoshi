#include "amoled_v1_wifi_policy.h"
#include <assert.h>

int main(void)
{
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
