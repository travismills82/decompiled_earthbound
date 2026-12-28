# Insert tile hooks into the pinned engine in the build directory only. Pin the
# exact source so an upstream change cannot silently bypass a draw path.
file(SHA256 "${SOURCE}" digest)
if(NOT digest STREQUAL "854edb037aa4dcc939dd00d4bc6b1ea01024ac0be44d942b784ae59034847865")
  message(FATAL_ERROR "Unexpected PPU renderer revision. Use scripts/sources.py with the pinned engine.")
endif()
file(READ "${SOURCE}" src)
macro(edit old new)
  string(FIND "${src}" "${old}" found)
  if(found LESS 0)
    message(FATAL_ERROR "Missing PPU hook: ${old}")
  endif()
  string(REPLACE "${old}" "${new}" src "${src}")
endmacro()
edit("#include <limits.h>" "#include <limits.h>\n#include \"hd.h\"")
edit("int emit_lo, emit_hi;" "int emit_lo, emit_hi, hd_offset;")
edit("ctx.emit_lo = 0;" "ctx.emit_lo = 0; ctx.hd_offset = 0;")
edit("temp_ctx.main = temp_main;" "temp_ctx.main = temp_main; temp_ctx.hd_offset = EB_VIEWPORT_PAD_LEFT;")
edit("uint32_t left_w = best_bg[dst_start];" [=[if (eb_graphics == EB_CUSTOM) hd_clamp(dst_start, count);
        uint32_t left_w = best_bg[dst_start];]=])
edit("bool hflip, int screen_x, uint8_t prio_bit" "bool hflip, bool vflip, int screen_x, uint8_t prio_bit")
edit("pl[i].hflip, pl[i].screen_x" "pl[i].hflip, pl[i].vflip, pl[i].screen_x")
edit("hflip, screen_x, prio_bit, palette," "hflip, vflip, screen_x, prio_bit, palette,")
edit("hflip, out_x, prio_bit, palette," "hflip, vflip, out_x, prio_bit, palette,")
edit("(entry >> 14) & 1, x, (entry >> 13)" "(entry >> 14) & 1, entry >> 15, x, (entry >> 13)")
edit("static uint16_t cgram_render[256];" "static uint16_t cgram_render[256];\n#include \"hd_tiles.inc\"")
edit("const uint8_t *tile_data = &ppu.vram[tile_addr];" [=[const uint8_t *tile_data = &ppu.vram[tile_addr];
    if (eb_hd_collect && hd_bg(ctx, tile_num, bpp, tile_data, palette, prio_bit,
                               screen_x, start_px, count, pixel_y, hflip, vflip)) return;]=])
edit("/* Tile row cache lookup for OBJ tiles (same cache as BG) */" [=[
            if (eb_hd_collect && hd_object(t, &ppu.vram[tile_addr], pal_base_idx, prio_key,
                                           tile_screen_x, pixel_y, hflip, vflip)) continue;]=])
edit("obj_color[screen_x] = rgb;" [=[obj_color[screen_x] = rgb;
                if (eb_graphics == EB_CUSTOM) hd_columns[screen_x].obj = 0;]=])
edit("/* Object sizes based on OBSEL:" "#include \"hd_composite.inc\"\n/* Object sizes based on OBSEL:")
edit("/* Border scanline — outside the renderable area */" "if (eb_graphics == EB_CUSTOM) hd_reset_row();")
edit("void ppu_prepare_frame(void) {" [=[void ppu_prepare_frame(void) {
    if (eb_graphics == EB_CUSTOM) {
        for (unsigned i=0; i<64; i++) memset(hd_tables[i].seen,0,sizeof hd_tables[i].seen);
    }]=])
edit("send_scanline(y, line_out);" [=[if (eb_graphics == EB_CUSTOM) hd_black_row(y);
            send_scanline(y, line_out);]=])
edit("/* Fast path for the dominant case" [=[if (eb_graphics == EB_CUSTOM && hd_used) {
                HdLine line = {best_bg, sub_bg_color, sub_bg_gp, obj_color, obj_prio, obj_thresh,
                    eff_tm_line, eff_ts_line, cm_prevented_line, out_lut, backdrop, fixed_color,
                    math_layers, scanline_has_obj, color_math_active, need_sub, subtract_mode,
                    half_math, no_windows, apply_out_lut, row_is_vgutter, gutter_lo, gutter_hi};
                hd_composite(&line, out_y, x_start, x_end, fb_x_offset);
            }
            /* Fast path for the dominant case]=])
edit("send_scanline(out_y, line_out);" [=[if (eb_graphics == EB_CUSTOM) hd_expand_row(out_y, line_out);
        send_scanline(out_y, line_out);]=])
file(WRITE "${OUTPUT}" "${src}")
