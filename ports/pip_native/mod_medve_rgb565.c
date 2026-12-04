/* Small MicroPython binding for the dependency-free RGB565 Noto renderer.
 * No global framebuffer state, no allocations in the drawing hot path.
 */
#include "py/binary.h"
#include "py/obj.h"
#include "py/runtime.h"

#include "rgb565_font.h"

static mp_obj_t medve_draw_text_into(size_t n_args, const mp_obj_t *args)
{
    (void)n_args;
    mp_buffer_info_t dst, glyphs, widths, offsets, spans;
    mp_get_buffer_raise(args[0], &dst, MP_BUFFER_WRITE);
    mp_get_buffer_raise(args[3], &glyphs, MP_BUFFER_READ);
    mp_get_buffer_raise(args[8], &widths, MP_BUFFER_READ);
    mp_get_buffer_raise(args[9], &offsets, MP_BUFFER_READ);
    mp_get_buffer_raise(args[10], &spans, MP_BUFFER_READ);

    /* A writable byte buffer is required; never index typed arrays as bytes. */
    if (dst.typecode != BYTEARRAY_TYPECODE &&
        dst.typecode != 'B' && dst.typecode != 'b') {
        mp_raise_TypeError(MP_ERROR_TEXT("RGB565 buffer must be byte-addressed"));
    }
    int w = mp_obj_get_int(args[1]);
    int h = mp_obj_get_int(args[2]);
    int x = mp_obj_get_int(args[4]);
    int y = mp_obj_get_int(args[5]);
    int color = mp_obj_get_int(args[6]);
    if (color < 0 || color > 65535) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid RGB565 color"));
    }

    if (!medve_font_draw(dst.buf, dst.len, w, h,
                         glyphs.buf, glyphs.len, x, y, (uint16_t)color,
                         mp_obj_is_true(args[7]),
                         widths.buf, widths.len, offsets.buf, offsets.len,
                         spans.buf, spans.len)) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid RGB565 glyph data or bounds"));
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(medve_draw_text_into_obj, 11, 11, medve_draw_text_into);

static const mp_rom_map_elem_t medve_rgb565_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_medve_rgb565) },
    { MP_ROM_QSTR(MP_QSTR_FONT_ABI), MP_ROM_INT(1) },
    { MP_ROM_QSTR(MP_QSTR_draw_text_into), MP_ROM_PTR(&medve_draw_text_into_obj) },
};
static MP_DEFINE_CONST_DICT(medve_rgb565_globals, medve_rgb565_globals_table);
const mp_obj_module_t medve_rgb565_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&medve_rgb565_globals,
};
MP_REGISTER_MODULE(MP_QSTR_medve_rgb565, medve_rgb565_module);
