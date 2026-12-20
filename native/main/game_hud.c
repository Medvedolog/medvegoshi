/* Native LVGL game gauges, palette from desenho.py::STAT/TRAY/TRAY_BAR.
 * Displayed values are adapted from the actual C pet_t, and read-only.
 * Original HUD: hunger/fun/energy/health. Current C model: food/fun/
 * energy/LOVE: no disease/health field exists, so never claim health.
 */
#include "game_hud.h"
#include "pet_hud.h"
#include <stddef.h>
#include <string.h>

#include "touch_layout.h"

#if CONFIG_MEDVE_NATIVE_AMOLED_V2
enum { HUD_Y=260, HUD_W=368, HUD_HEIGHT=40, COL_X=8, COL_STEP=90,
       NAME_W=82, NAME_H=25, BAR_WIDTH=80, BAR_Y=27, BAR_H=9 };
static const char *const names[4] = {"Еда", "Радость", "Силы", "Ласка"};
#else
enum { HUD_Y = 221, HUD_W=240, NAME_W=49, NAME_H=18, HUD_HEIGHT = 31, COL_X = 7, COL_STEP = 59,
       BAR_WIDTH = 44, BAR_Y = 19, BAR_H = 7 };
static const char *const names[4] = {"Еда", "Рад", "Силы", "Ласка"};
#endif
static const uint32_t colors[4] = {
    0xFF8A2A,  /* hunger, original STAT['fome'] */
    0xE2508A,  /* joy, STAT['alegria'] */
    0x3A8AE8,  /* energy, STAT['energia'] */
    0x2EB060,  /* affection; green source palette, not health */
};

bool medve_game_hud_create(medve_game_hud_t *hud, lv_obj_t *parent)
{
    if (!hud || !parent || hud->tray) return false;
    memset(hud, 0, sizeof(*hud));
    lv_obj_t *tray = lv_obj_create(parent);
    hud->tray = tray;
    lv_obj_set_pos(tray, 0, HUD_Y);
    lv_obj_set_size(tray, HUD_W, HUD_HEIGHT);
    lv_obj_set_style_bg_color(tray, lv_color_hex(0x342A36), 0);
    lv_obj_set_style_border_width(tray, 0, 0);
    lv_obj_set_style_radius(tray, 0, 0);
    lv_obj_set_style_pad_all(tray, 0, 0);
    lv_obj_remove_flag(tray, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(tray, LV_OBJ_FLAG_CLICKABLE);
    for (int i = 0; i < 4; ++i) {
        const int x = COL_X + COL_STEP * i;
        lv_obj_t *name = lv_label_create(tray);
        lv_obj_set_style_text_font(name, &medve_ru_font, 0);
        lv_obj_set_style_text_color(name, lv_color_hex(0xFFF0D7), 0);
        lv_label_set_text(name, names[i]);
        lv_obj_set_pos(name, x, 0);
        lv_obj_set_size(name, NAME_W, NAME_H);

        lv_obj_t *bar = lv_bar_create(tray);
        hud->bars[i] = bar;
        hud->last[i] = -1;
        lv_obj_set_pos(bar, x, BAR_Y);
        lv_obj_set_size(bar, BAR_WIDTH, BAR_H);
        lv_bar_set_range(bar, 0, 100);
        lv_obj_set_style_radius(bar, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(bar, 0, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(bar, lv_color_hex(0x605464), LV_PART_MAIN);
        lv_obj_set_style_bg_color(bar, lv_color_hex(colors[i]),
                                  LV_PART_INDICATOR);
    }
    return true;
}

void medve_game_hud_update(medve_game_hud_t *hud, const pet_t *state)
{
    medve_pet_hud_t values;
    if (!hud || !hud->tray || !medve_pet_hud_read(state, &values)) return;
    const int next[4] = {values.food, values.fun, values.energy, values.love};
    for (int i = 0; i < 4; ++i) {
        if (hud->bars[i] && next[i] != hud->last[i]) {
            lv_bar_set_value(hud->bars[i], next[i], LV_ANIM_OFF);
            lv_obj_set_style_bg_color(hud->bars[i],
                lv_color_hex(next[i] < 25 ? 0xFF4444 : colors[i]),
                LV_PART_INDICATOR);
            hud->last[i] = next[i];
        }
    }
}
