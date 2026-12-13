# Document, Script, View & Input C11 API

English | [简体中文](../../zh-CN/api/embedded/document-script-view.md)

Headers: `include/aster/document.h`, `script.h`, `view.h`, `input.h` · CMake targets: `aster_html`, `aster_script`, `aster_view`

## Startup Wiring Order

1. `aster_create()` → install optional network & device providers → `aster_mount()`
2. `aster_document_create(aster, &doc)`
3. `aster_script_create(doc, &script_cfg, &script)`
4. `aster_view_create(doc, &view_cfg, &view)` *(optionally attach `aster_view_set_accelerator()`)*
5. `aster_document_load(doc, NULL, &html_opts)` *(default `"index.html"`)* or `aster_document_load_async()`
6. Pump + render loop → teardown: `aster_close()` → `aster_destroy()` *(automatically destroys child view/script/document)*

## Key Entry Points

### Document & Script (`document.h`, `script.h`)
- `aster_document_load(doc, "index.html", &opts)` — Streams mounted local HTML; returns `ASTER_OK` immediately if paused on async scripts/CSS (poll `aster_document_loading()` across `aster_pump()`).
- `aster_document_set_navigation_handler` / `aster_document_set_navigation_host` — Intercept same-window or target navigations.
- `AsterScriptConfig`: `log` callback, `stack_limit` (`0` = 256 KiB), `execution_limit_ns` (`0` = 1 s turn guard), `lookup_classic` (`.astbc` ROM bytecode hook), `local_storage`, `open_indexed_db`.
- `aster_script_hotpath_enable/reset/snapshot` — Read `AsterHotpathStats` (DOM mutations, selector/event timing, wrapper counts, QuickJS object stats).

### View, Fonts, IME, Spatial Focus & Incremental Rendering (`view.h`, `text.h`)
- `AsterViewConfig`: `backend` (`ASTER_CAIRO` / `ASTER_THORVG`), `width`, `height`, `fonts`/`font_count`, `register_host_fonts` / `host_fonts_context` (optional OS/ROM font stream hook invoked after `config->fonts` and before the built-in 8.9 KiB Noto Sans ASCII fallback), `glyph_cache_bytes`, `compositor_cache_bytes` (`ASTER_VIEW_CACHE_AUTO` or `0` to disable), `device_pixel_ratio`, `font_cache_tier`, `transparent_background`, `ime_changed` / `ime_context`, `navigation_mode` (`ASTER_NAV_DEFAULT` / `ASTER_NAV_SPATIAL`), `wait_dialog`.
- **OS-Agnostic External Font Streams (`text.h`, `view.h`)**: Supply `AsterFontStream` (`read`, `close`, `size`, `face_index`) via `aster_view_add_font_stream()` (or `aster_text_add_font_stream()`) so OS system fonts, Flash/ROM XIP fonts, or mmap fonts stream pages through Aster's LRU cache without copying full font files into the instance heap budget; `aster_text_add_builtin_font()` registers the embedded 8.9 KiB Noto Sans Regular ASCII fallback font.
- `aster_view_share_presentation(member, source)` — Shares a primary view's graphics, text, and accelerator domain with an auxiliary `Aster` instance (such as sibling browser tabs or overlay views); call before `aster_view_create()`. `source` must outlive every member.
- `aster_view_set_display(view, w, h, dpr)` — Atomically updates logical viewport and backing HiDPI ratio.
- `aster_view_render_blocked(view)` — Returns `true` while parser-inserted render-blocking stylesheets are pending so hosts can suppress first-paint FOUC.
- `aster_view_render_changes(view, target, lost, &dirty_union)` — Paints only dirty areas onto a persistent premultiplied `0xAARRGGBB` target. Pass `lost = true` after surface reallocation.
- `aster_view_present_regions(view, &rects)` — Returns up to `ASTER_VIEW_MAX_PRESENT_REGIONS` (8) pending dirty rectangles for partial scanout.
- `aster_view_presented(view)` — **Must be called after the host accepts/submits pixels** to clear accumulated damage.
- **Host IME Contract**: `aster_view_ime_state(view, &state)` / `aster_view_set_ime_callback(view, cb, ctx)` expose deduplicated `AsterImeState` (`active`, `composing`, 10 `AsterImePurpose` hints: `TEXT`/`SEARCH`/`URL`/`EMAIL`/`TEL`/`NUMERIC`/`DECIMAL`/`PASSWORD`/`MULTILINE`, plus `caret` and `control` CSS-pixel rects); `aster_view_caret_rect(view, &rect)` queries the caret box directly.
- **2D Spatial & Rotary Focus Navigation**: `aster_view_set_navigation_mode(view, ASTER_NAV_SPATIAL)` and `aster_view_focus_move(view, dir, &moved)` (`UP`/`DOWN`/`LEFT`/`RIGHT`/`NEXT`/`PREV`) drive D-Pad, keypad, remote, and rotary encoder navigation with automatic `:focus-visible` and scroll-into-view.
- `aster_view_compositor_stats(view)` — Live/peak layer bytes, captures, reuses, and repair pixels.

### Input & Standard Linux evdev Source (`input.h`)
- `aster_input_post(aster, &ev)` / `aster_input_post_coalesced(aster, &ev)` — Posts pointer (`MOUSE`/`TOUCH`), wheel, key, `TEXT_INPUT`, `COMPOSITION_START/UPDATE/END`, focus, resize, or visibility events (FIFO up to 512 pending records).
- `aster_input_encode` / `aster_input_decode` — Portable `AIN1` binary record format for deterministic replay.
- `aster_input_source_open/fds/poll/rescan/close` — Built-in Linux `evdev` mouse, keyboard, multi-touch, and rotary encoder (`ASTER_INPUT_CAP_ROTARY`) auto-discovery feeding directly into `aster_input_post_coalesced`.

## Minimal Render & Input Loop Example

```c
AsterViewConfig vcfg;
aster_view_config_init(&vcfg);
vcfg.backend = ASTER_CAIRO;
vcfg.width = 800; vcfg.height = 480;
vcfg.fonts = board_fonts; vcfg.font_count = board_font_count;

AsterView *view = NULL;
aster_view_create(doc, &vcfg, &view);
aster_document_load(doc, NULL, &(AsterHTMLOptions){ .scripting = true });

/* Inside owner-thread loop */
AsterPixelRect dirty = {0};
if (aster_view_render_changes(view, target, surface_lost, &dirty) == ASTER_OK &&
    dirty.width > 0 && dirty.height > 0) {
    const AsterPixelRect *regions = NULL;
    size_t count = aster_view_present_regions(view, &regions);
    host_blit_regions_to_display(target, regions, count);
    aster_view_presented(view);
}
```
