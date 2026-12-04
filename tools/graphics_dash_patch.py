# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Pinned CPU stroke fixes. Preserve phase, zero cuts and closed joins."""
def cairo_dash(name, text, once):
    if name == 'cairo-gstate.c':
        text = once(text, 'if (dash[i] == 0 && i > 0 && i < num_dashes - 1)',
                    'if (FALSE) /* Aster: zero intervals cut joins; retain the list. */')
        text = once(text, 'if (dash_total - on_total < CAIRO_FIXED_ERROR_DOUBLE)', 'if (FALSE) /* Aster: zero gaps are not a solid stroke. */')
    if name == 'cairo-path-stroke-traps.c':
        start=text.index('    if (stroker->dash.dash_on && ! stroker->has_current_face) {')
        end=text.index('    return CAIRO_STATUS_SUCCESS;', start)
        text=text[:start]+'    /* Aster: an exhausted gap at the path end adds no new dash. */\n    stroker->current_face.point = *point;\n\n'+text[end:]
        text=once(text, '} else if (! stroker->has_first_face && stroker->dash.dash_starts_on) {',
                  '} else if (step_length > 0 && ! stroker->has_first_face && stroker->dash.dash_starts_on) {')
        text=once(text, '    if (remain) {\n\t\t/* Cap dash end',
                  '    if (remain || step_length >= stroker->dash.dash_remain) {\n\t\t/* Cap dash end')
    if name == 'cairo-path-stroke-boxes.c':
        start=text.index('    if (stroker->dash.dash_on && ! dash_on &&')
        end=text.index('    stroker->current_point = *point;',start)
        text=text[:start]+text[end:]
        text=text.replace('    cairo_bool_t dash_on = FALSE;\n','').replace('\n\t    dash_on = TRUE;','').replace('\n\t    dash_on = FALSE;','')
        text=once(text, 'is_horizontal | (remain <= 0.) << 2',
                  'is_horizontal | ((remain <= 0. && step_length / sf < stroker->dash.dash_remain) << 2)')
    if name == 'cairo-path-stroke.c':
        start=text.index('    if (stroker->dash.dash_on && ! stroker->has_current_face) {')
        end=text.index('    stroker->current_point = *p2;',start)
        text=text[:start]+text[end:]
        text=once(text, 'else if (! stroker->has_first_face &&\n\t\t       stroker->dash.dash_starts_on)',
                  'else if (step_length > 0 && ! stroker->has_first_face &&\n\t\t       stroker->dash.dash_starts_on)')
        text=once(text, '    if (remain) {\n\t\t/* Cap dash end',
                  '    if (remain || step_length >= stroker->dash.dash_remain) {\n\t\t/* Cap dash end')
    return text

def thorvg_dash(name,text,once):
    if name=='tvgSwCommon.h':
        marker='    float curLen = 0;\n'
        text=once(text,marker,marker+'    uint32_t firstCommand = 0, firstPoint = 0;\n    bool startsOn = false;\n')
    if name!='tvgSwShape.cpp':return text
    for threshold in ('1.0f','0.1f'):
        start=text.index('        if (dash.curLen < '+threshold+' && !tvg::zero(len)) {')
        end=text.index('\n        }',start)+len('\n        }')
        text=text[:start]+'        // Aster: preserve the fractional remainder across path commands.'+text[end:]
    text=once(text,'    dash.move = true;\n}\n\nstatic SwOutline*',
        '    dash.move = true;\n    dash.firstCommand = dash.path->cmds.count;\n    dash.firstPoint = dash.path->pts.count;\n    dash.startsOn = !dash.curOpGap && dash.curLen > 0;\n}\n\nstatic SwOutline*')
    before='    _dashLineTo(dash, dash.ptStart, validPoint);\n}'
    after='''    _dashLineTo(dash, dash.ptStart, validPoint);
    // Aster: join the surviving first/last runs across a closed seam. Rotate
    // the first run behind the last, removing its MoveTo. No extra allocation.
    if (!dash.startsOn || dash.curOpGap || dash.curLen <= 0 || dash.move) return;
    auto& commands = dash.path->cmds;
    auto& points = dash.path->pts;
    auto first = dash.firstCommand, split = first + 1;
    auto pointSplit = dash.firstPoint + 1;
    while (split < commands.count && commands[split] != PathCommand::MoveTo) {
        pointSplit += commands[split] == PathCommand::CubicTo ? 3 : 1;
        ++split;
    }
    if (split == commands.count) { dash.path->close(); return; }
    std::rotate(commands.data + first, commands.data + split, commands.data + commands.count);
    std::rotate(points.data + dash.firstPoint, points.data + pointSplit, points.data + points.count);
    auto erase = commands.count - (split - first);
    memmove(commands.data + erase, commands.data + erase + 1, (commands.count - erase - 1) * sizeof(PathCommand));
    --commands.count;
    erase = points.count - (pointSplit - dash.firstPoint);
    memmove(points.data + erase, points.data + erase + 1, (points.count - erase - 1) * sizeof(Point));
    --points.count;
}'''
    text=once(text,before,after)
    text=once(text,'#include "tvgSwCommon.h"','#include "tvgSwCommon.h"\n#include <algorithm>')
    return text
