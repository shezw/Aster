# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare every component-value case without changing source expectations."""
import json
from pathlib import Path
import subprocess
import sys

binary, corpus, output = map(Path, sys.argv[1:])
kinds = ['eof', 'ident', 'function', 'at-keyword', 'hash', 'string', 'bad-string',
         'url', 'bad-url', 'delim', 'number', 'percentage', 'dimension', 'space',
         '<!--', '-->', ':', ';', ',', '(', ')', '[', ']', '{', '}', 'unicode-range']


def components(tokens, begin, end):
    result, i = [], begin
    while i < end:
        token = tokens[i]; kind = kinds[token['kind']]; i += 1
        if kind == 'eof': break
        if kind in ('(', '[', '{', 'function'):
            close = token['match']
            children = components(tokens, i, close)
            result.append(([kind, token['text']] if kind == 'function' else [{'(': '()', '[': '[]', '{': '{}'}[kind]]) + children)
            i = min(close + 1, end)
        elif kind in (')', ']', '}'): result.append(['error', kind])
        elif kind in ('bad-string', 'bad-url'): result.append(['error', kind])
        elif kind in ('number', 'percentage', 'dimension'):
            value = [kind, token['representation'], token['number'], 'integer' if token['flags'] & 1 else 'number']
            if kind == 'dimension': value.append(token['text'])
            result.append(value)
        elif kind == 'hash': result.append([kind, token['text'], 'id' if token['flags'] & 2 else 'unrestricted'])
        elif kind in ('ident', 'at-keyword', 'string', 'url'): result.append([kind, token['text']])
        elif kind == 'unicode-range': result.append([kind, token['range_start'], token['range_end']])
        elif kind == 'space': result.append(' ')
        elif kind == 'delim':
            value = token['text']
            # Historical corpus serializes adjacent attribute-match/column
            # punctuation together; the modern tokenizer keeps delim tokens.
            if i < end and token['end'] == tokens[i]['start'] and tokens[i]['kind'] == 9:
                pair = value + tokens[i]['text']
                if pair in ('~=', '|=', '^=', '$=', '*=', '||'): value = pair; i += 1
            result.append(value)
        else: result.append(kind)
        if token['flags'] & 4:
            result.append(['error', 'eof-in-' + kind])
    return result


def grammar(reply, mode):
    if mode == 'An+B': return reply['anb']
    if 'error' in reply: return ['error', reply['error']]
    result = []
    for item in reply['items']:
        if item['kind'] == 3: result.append(['error', 'invalid']); continue
        values = components(reply['tokens'], item['begin'], item['end'])
        if item['kind'] == 2:
            result.append(['declaration', item['name'], values, item['important']])
        else:
            block = components(reply['tokens'], item['block_begin'], item['block_end']) if item['has_block'] else None
            result.append(['at-rule', item['name'], values, block] if item['kind'] == 1 else ['qualified rule', values, block])
    return result[0] if mode.startswith('one_') and result else result


process = subprocess.Popen([str(binary)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
reports = []
differences = json.loads((Path(__file__).with_name("css-syntax-differences.json")).read_text())["cases"]
reviewed = {(v["file"], v["index"]): v for v in differences}
unexpected = []
seen = set()
for mode in ('component_value_list', 'one_component_value', 'stylesheet', 'rule_list', 'one_rule',
             'declaration_list', 'one_declaration', 'blocks_contents', 'An+B'):
    cases = json.loads((corpus / (mode + '.json')).read_text())
    failures = []
    for index in range(0, len(cases), 2):
        source, expected = cases[index:index+2]
        # This corpus predates contextual unicode-range tokenization. Explicitly
        # exercise that mode; ordinary runtime parsing defaults off.
        process.stdin.write(json.dumps({'text': source, 'ranges': True, 'mode': mode}) + '\n'); process.stdin.flush()
        line = process.stdout.readline()
        if not line: raise RuntimeError('CSS runner stopped at ' + mode + ':' + str(index // 2))
        reply = json.loads(line)
        if reply['status'] != 'ok': actual = None
        elif mode in ('component_value_list', 'one_component_value'):
            actual = components(reply['tokens'], 0, len(reply['tokens']))
            if mode == 'one_component_value':
                while actual and actual[0] == ' ': actual.pop(0)
                while actual and actual[-1] == ' ': actual.pop()
                actual = ['error', 'empty'] if not actual else actual[0] if len(actual) == 1 else ['error', 'extra-input']
        else: actual = grammar(reply, mode)
        if actual != expected:
            failure = {'index': index // 2, 'input': source, 'expected': expected, 'actual': actual, 'status': reply['status']}
            key = (mode + '.json', index // 2)
            known = reviewed.get(key)
            if known and source == known['input'] and expected == known['legacy'] and actual == known['modern']:
                failure['profile_difference'] = known['reason']; seen.add(key)
            else: unexpected.append(failure)
            failures.append(failure)
    report = {'file': mode + '.json', 'cases': len(cases)//2, 'passed': len(cases)//2-len(failures), 'failures': failures}
    reports.append(report)
    print(json.dumps({key: value for key, value in report.items() if key != 'failures'}))
process.stdin.close(); code = process.wait()
output.write_text(json.dumps(reports, ensure_ascii=True, indent=2) + '\n')
missing = set(reviewed) - seen
if missing: print('Expected profile differences changed:', sorted(missing))
print('Unexpected failures:', len(unexpected), '; explicit modern/legacy differences:', len(seen))
sys.exit(bool(code or unexpected or missing))
