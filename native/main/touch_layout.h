#ifndef MEDVE_TOUCH_LAYOUT_H
#define MEDVE_TOUCH_LAYOUT_H
#include "sdkconfig.h"
#include "lvgl.h"

extern const lv_font_t medve_ru_font;
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
extern const lv_font_t medve_ru_touch_font;
#define MEDVE_TOUCH_FONT (&medve_ru_touch_font)
#else
#define MEDVE_TOUCH_FONT (&medve_ru_font)
#endif

/* The same clear feedback on every V2 touch target, without a moving
 * shadow or geometry change. Scrolling still cancels a held LVGL press. */
static inline void medve_touch_feedback(lv_obj_t *button)
{
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x134e6f), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_width(button, 3, LV_PART_MAIN);
    lv_obj_set_style_border_opa(button, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_color(button, lv_color_hex(0xffd166), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_PRESSED);
#else
    (void)button;
#endif
}

/* Child labels must use the button's usable width, not the old 240px grid.
 * Keep the parent as the only touch target and wrap at word boundaries. */
static inline void medve_touch_caption(lv_obj_t *button, lv_obj_t *caption, int width)
{
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    medve_touch_feedback(button);
    lv_obj_set_style_pad_all(button, 0, 0);
    lv_obj_set_style_text_font(caption, MEDVE_TOUCH_FONT, 0);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(caption, width - 10);
    lv_label_set_long_mode(caption, LV_LABEL_LONG_WRAP);
#else
    (void)button;
    (void)caption;
    (void)width;
#endif
}
#endif
