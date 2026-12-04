# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Checked QuickJS regexp compiler OOM guards, before bytecode decoding/backpatch."""
import hashlib
import json
from pathlib import Path
import sys
source,output=map(Path,sys.argv[1:]);original=(source/'libregexp.c').read_text();text=original

def replace(before,after,count=1):
    global text
    if text.count(before)!=count:raise RuntimeError('RegExp patch precondition changed: '+before[:100])
    text=text.replace(before,after)

# The same bytecode engine serves native HTML controls and ECMAScript realms.
replace('#include "libregexp.h"', '#include "libregexp.h"\n#include "regexp_env.h"\n'
        '#define lre_realloc aster_regexp_resize\n#define lre_check_stack_overflow aster_regexp_stack\n'
        '#define lre_check_timeout aster_regexp_timeout')

# ClassSet punctuation is restricted only in [...] and in its string alternatives.
# Ordinary RegExp constructor source can contain a bare slash or hyphen.
replace('get_class_atom(s, NULL, &p, FALSE)', 'get_class_atom(s, NULL, &p, TRUE)')
replace('if (s->unicode_sets && p[1] == c)', 'if (inclass && s->unicode_sets && p[1] == c)')
replace('if (s->unicode_sets) {\n            /* invalid characters',
        'if (inclass && s->unicode_sets) {\n            /* invalid characters')
replace('        default_escape:\n            p--;',
        '        default_escape:\n'
        '            if (inclass && s->unicode_sets && c && strchr("&!#%,:;<=>@`~", c))\n'
        '                break;\n            p--;')

# Every alternative, including an empty one following a failed goto emission,
# must reject a truncated buffer before returning to disjunction backpatching.
replace('    start = s->byte_code.size;\n    for(;;) {',
        '    if (dbuf_error(&s->byte_code) || dbuf_error(&s->group_names))\n        return re_parse_out_of_memory(s);\n    start = s->byte_code.size;\n    for(;;) {')
replace('        ret = re_parse_term(s, is_backward_dir);\n        if (ret)\n            return ret;',
        '        ret = re_parse_term(s, is_backward_dir);\n        if (ret)\n            return ret;\n        if (dbuf_error(&s->byte_code) || dbuf_error(&s->group_names))\n            return re_parse_out_of_memory(s);')
# The quantifier optimizer reads its already emitted atom before allocating.
replace('    if (last_atom_start >= 0) {',
        '    if (dbuf_error(&s->byte_code) || dbuf_error(&s->group_names))\n        return re_parse_out_of_memory(s);\n    if (last_atom_start >= 0) {')
# Unicode string-set emission owns a temporary sorting table on every exit.
replace('                last_match_pos = re_emit_op_u32(s, REOP_goto, last_match_pos);',
        '                last_match_pos = re_emit_op_u32(s, REOP_goto, last_match_pos);\n                if (dbuf_error(&s->byte_code)) {\n                    lre_realloc(s->opaque, tab, 0);\n                    return re_parse_out_of_memory(s);\n                }')
replace('            if (!is_last)\n                put_u32(s->byte_code.buf + split_pos,',
        '            if (dbuf_error(&s->byte_code)) {\n                lre_realloc(s->opaque, tab, 0);\n                return re_parse_out_of_memory(s);\n            }\n            if (!is_last)\n                put_u32(s->byte_code.buf + split_pos,')
replace('        /* patch the \'goto match\' */',
        '        if (dbuf_error(&s->byte_code)) {\n            lre_realloc(s->opaque, tab, 0);\n            return re_parse_out_of_memory(s);\n        }\n        /* patch the \'goto match\' */')
# A failed optional named-group append must not return a malformed success.
replace('        dbuf_put(&s->byte_code, s->group_names.buf, s->group_names.size);',
        '        dbuf_put(&s->byte_code, s->group_names.buf, s->group_names.size);\n        if (dbuf_error(&s->byte_code)) {\n            re_parse_out_of_memory(s);\n            goto error;\n        }')
output.mkdir(parents=True,exist_ok=True);(output/'libregexp.c').write_text(text)
(output/'regexp-patches.json').write_text(json.dumps({'version':'2026-06-04','source_sha256':hashlib.sha256(original.encode()).hexdigest(),'patched_sha256':hashlib.sha256(text.encode()).hexdigest(),'changes':['Share runtime allocation and interrupt hooks','Apply Unicode-set punctuation rules only inside a class or class string','Reject truncated regexp bytecode before disjunction backpatch and quantifier inspection','Release Unicode string sorting tables on emission failure','Reject named-group buffer append failure']},indent=2)+'\n')
