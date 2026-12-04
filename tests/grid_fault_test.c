/* Aster | Grid allocation and cleanup | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "test_memory.h"
#include "grid.h"

typedef AsterStatus (*Operation)(Aster *, const CssSyntax *);

static AsterStatus tracks(Aster *aster, const CssSyntax *syntax)
{
    CssNumericContext context = {.font_size = 16, .percent_basis = 300};
    CssGridTracks *list = NULL;
    CssRange range = {0, (uint32_t)syntax->count - 1};
    AsterStatus status = css_grid_tracks_compute(aster, syntax, range, &context, &list);
    if (status == ASTER_OK) {
        CHECK(list && list->count == 12 && list->line_count == 24);
    } else {
        CHECK(!list);
    }
    css_grid_tracks_release(list);
    return status;
}

static AsterStatus template_rows(Aster *aster, const CssSyntax *syntax)
{
    CssNumericContext context = {.font_size = 16, .percent_basis = 300};
    CssGridTracks *list = NULL;
    CssRange range = {0, (uint32_t)syntax->count - 1};
    AsterStatus status = css_grid_tracks_compute(aster, syntax, range, &context, &list);
    if (status == ASTER_OK) {
        CHECK(list && list->count == 2);
    } else {
        CHECK(!list);
    }
    css_grid_tracks_release(list);
    return status;
}

static AsterStatus areas(Aster *aster, const CssSyntax *syntax)
{
    CssGridAreas *list = NULL;
    CssRange range = {0, (uint32_t)syntax->count - 1};
    AsterStatus status = css_grid_areas_compute(aster, syntax, range, &list);
    if (status == ASTER_OK) {
        CHECK(list && list->count == 18 && list->rows == 2 && list->columns == 18);
    } else {
        CHECK(!list);
    }
    css_grid_areas_release(list);
    return status;
}

static AsterStatus placement(Aster *aster, const CssSyntax *unused)
{
    (void)unused;
    ViewGridExtent axes[2] = {{.explicit_count = 130}, {.axis = GRID_ROWS}};
    ViewGridItem items[12];
    for (unsigned i = 0; i < 12; ++i) {
        items[i] = (ViewGridItem){.node = i, .axis = {{VIEW_GRID_AUTO, 65}, {VIEW_GRID_AUTO, 2}}};
    }
    AsterStatus status = view_grid_place(aster, items, 12, axes, false, false);
    if (status == ASTER_OK) {
        CHECK(items[11].axis[0].start == 65 && items[11].axis[1].start == 10);
    }
    return status;
}

static void sweep(Operation operation, const char *input)
{
    TestMemory memory = {0};
    Aster *aster = test_instance(&memory);
    CssSyntax syntax;
    OK(css_tokenize(aster, input, strlen(input), false, &syntax));
    size_t bytes = memory.bytes, blocks = memory.blocks, start = memory.calls;
    OK(operation(aster, &syntax));
    size_t allocations = memory.calls - start;
    CHECK(allocations && memory.bytes == bytes && memory.blocks == blocks);
    for (size_t i = 1; i <= allocations; ++i) {
        memory.fail_at = memory.calls + i;
        CHECK(operation(aster, &syntax) == ASTER_NOMEM);
        CHECK(memory.bytes == bytes && memory.blocks == blocks);
    }
    memory.fail_at = 0;
    OK(operation(aster, &syntax));
    css_syntax_destroy(&syntax);
    OK(aster_destroy(aster));
    CHECK(!memory.bytes && !memory.blocks);
    printf("%zu allocation failures recovered\n", allocations);
}

int main(void)
{
    sweep(tracks, "repeat(12, [lane] minmax(calc(20% + 2px), 1fr) [edge])");
    sweep(areas, "\"a b c d e f g h i j k l m n o p q r\" \"a b c d e f g h i j k l m n o p q r\"");
    sweep(template_rows, "[top] \"a a\" 1fr [mid] [next] \"b c\" [end]");
    sweep(placement, "");
    return 0;
}
