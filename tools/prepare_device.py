# Aster | A S T E R | 2026-11-21
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Generate matching Provider, native dispatch and JS bindings for one product."""
import argparse
from pathlib import Path
from device_catalog import EVENTS, KINDS, METHODS

BANNER = '/* Aster | Generated from tools/device_catalog.py.\n * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */\n'
LEGACY = [m for m in METHODS if m.legacy]

def write(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_text() != content:
        path.write_text(content)

def parameters(m, sync):
    if m.cname == 'kv_set':
        return ['const void *key', 'size_t key_length', 'const void *value', 'size_t value_length', 'uint64_t timeout_ns']
    inputs = []
    for role, name in m.args:
        if role in ('s', 'v', 'a'):
            inputs.append('uint32_t ' + name)
        elif role in ('b', 't'):
            inputs.extend(['const void *' + name, 'size_t length'])
        else:
            if sync:
                inputs.append('void *output')
            inputs.append('size_t capacity')
    if sync and m.result == 'duplex':
        inputs.append('void *output')
    args = inputs + ['uint64_t timeout_ns']
    if sync and m.result != 'void':
        args.append('uint32_t *value' if m.result == 'number' else 'size_t *count')
    return args

def signature(m, sync, provider):
    name = m.name if provider and not m.legacy else m.cname
    name += '_sync' if sync else ''
    prefix = ['void *context', 'void *handle'] if provider else ['AsterDevice *device']
    if provider and not sync:
        prefix.append('uint64_t request_id')
    args = prefix + parameters(m, sync)
    if not provider and not sync:
        args.extend(['AsterDeviceCompletion completion', 'void *context', 'uint64_t *id'])
    fn = f'(*{name})' if provider else f'aster_{name}'
    return f'AsterStatus {fn}(' + ', '.join(args) + ')'

def public_header():
    out = [BANNER, '#ifndef ASTER_DEVICE_METHODS_H', '#define ASTER_DEVICE_METHODS_H',
           '#include "aster.h"', '#ifdef __cplusplus', 'extern "C" {', '#endif',
           'typedef struct AsterDevice AsterDevice;', 'typedef struct AsterDeviceResult AsterDeviceResult;',
           'typedef void (*AsterDeviceCompletion)(Aster *, const AsterDeviceResult *, void *);',
           'typedef enum {']
    out += [f'    ASTER_DEVICE_{k.upper()} = {v},' for k,v in KINDS.items()]
    out += ['    ASTER_DEVICE_CUSTOM = 0x10000', '} AsterDeviceKind;', 'typedef enum {']
    out += [f'    {m.symbol} = 0x{m.op:03x},' for m in METHODS]
    out += ['    ASTER_DEVICE_EXTENSION = 0x10000','} AsterDeviceOperation;', 'typedef enum {',
            '    ASTER_GPIO_CHANGED = 1, ASTER_UART_DATA = 2, ASTER_BLE_ADVERTISEMENT = 3,',
            '    ASTER_BLE_NOTIFICATION = 4, ASTER_BLE_DISCONNECTED = 5, ASTER_DEVICE_STATE_CHANGED = 6,']
    out += [f'    ASTER_{k.upper()}_{event.upper()} = {value},' for k in EVENTS for event,value in EVENTS[k].items() if value > 6]
    out += ['} AsterDeviceEventType;', '/* Capability bits are interpreted together with the device kind. */','typedef enum {']
    out += [f'    ASTER_METHOD_{m.cname.upper()} = {m.bit},' for m in METHODS]
    out += [f'    ASTER_METHOD_COUNT = {max(m.bit for m in METHODS)+1}', '} AsterDeviceMethod;',
            '#define ASTER_DEVICE_ABI_MAJOR 3u', 'typedef struct {', '    uint32_t abi_major, struct_size;',
            '    AsterStatus (*open)(void *context, Aster *, void **handle);',
            '    void (*cancel)(void *, void *handle, uint64_t request_id);',
            '    AsterStatus (*watch)(void *, void *handle, AsterDeviceEventType, uint64_t subscription_id);',
            '    void (*unwatch)(void *, void *handle, uint64_t subscription_id);',
            '    void (*close)(void *, void *handle);', '    void (*destroy)(void *);']
    for m in sorted(LEGACY,key=lambda m:m.bit):
        out += ['    '+signature(m,s,True)+';' for s in (False,True)]
    out += ['    /* Only the registered kind is active. The prefix above is the original v3 ABI. */','    union {']
    for k in KINDS:
        out += ['        struct {']
        for m in METHODS:
            if m.kind == k and not m.legacy:
                out += ['            '+signature(m,s,True)+';' for s in (False,True)]
        out += ['        } '+k+';']
    out += ['    } extra;', '} AsterDeviceOps;', '']
    for m in METHODS:
        out += [signature(m,s,False)+';' for s in (False,True)]
    out += ['#ifdef __cplusplus','}', '#endif','#endif','']
    return '\n'.join(out)

def call_values(m, sync):
    if m.cname == 'kv_set':
        return ['c->data', 'c->selector', '(const uint8_t *)c->data + c->selector',
                'c->length - c->selector', 'c->timeout_ns']
    args=[]
    for role,_ in m.args:
        if role in ('s','a'): args.append('c->selector')
        elif role=='v': args.append('c->value')
        elif role in ('b','t'): args.extend(['c->data','c->length'])
        else:
            if sync: args.append('output')
            args.append('c->result_capacity')
    if sync and m.result=='duplex': args.append('output')
    args.append('c->timeout_ns')
    if sync and m.result!='void': args.append('&r->value' if m.result=='number' else '&count')
    return args

def call_initializer(m):
    if m.cname == 'kv_set':
        # Only the mock adapter uses this initializer. The dispatcher has split
        # one retained buffer into adjacent key/value slices; assert that contract.
        return ('if ((const uint8_t *)key + key_length != value) return ASTER_INVALID;\n'
                '    AsterDeviceCall call = {.operation = ASTER_KV_SET, .selector = (uint32_t)key_length, '
                '.data = key, .length = key_length + value_length, .timeout_ns = timeout_ns};')
    fields = [f'.operation = {m.symbol}', '.timeout_ns = timeout_ns']
    for role,name in m.args:
        if role in ('s','a'): fields.append('.selector = '+name)
        elif role=='v': fields.append('.value = '+name)
        elif role in ('b','t'): fields.extend(['.data = '+name,'.length = length'])
        else: fields.append('.result_capacity = capacity')
    if m.result=='duplex': fields.append('.result_capacity = length')
    return 'AsterDeviceCall call = {'+', '.join(fields)+'};'

def facade(m,sync):
    if m.cname == 'kv_set':
        mode = 'true, NULL, NULL, NULL' if sync else 'false, completion, context, id'
        return [signature(m,sync,False), '{',
                '    return device_kv_set_parts(device, key, key_length, value, value_length, timeout_ns, '+mode+');',
                '}', '']
    out=[signature(m,sync,False),'{','    '+call_initializer(m)]
    if not sync:
        out+=['    return aster_device_call(device, &call, completion, context, id);']
    else:
        ptr='value' if m.result=='number' else 'count'
        if m.result!='void':
            out += [f'    if (!{ptr}) return ASTER_INVALID;',f'    *{ptr} = 0;']
        dest='output' if m.result in ('bytes','duplex','exact') else 'NULL'
        out+=['    AsterDeviceSyncResult result;',f'    AsterStatus status = aster_device_call_sync(device, &call, {dest}, &result);']
        if m.result!='void':
            field='value' if m.result in ('number','written') else 'length'
            out += [f'    if (status == ASTER_OK) *{ptr} = result.{field};']
        out+=['    return status;']
    return out+['}','']

def generate(out,enabled,kinds,event_names):
    methods=[m for m in METHODS if m.cname in enabled]
    # Fragment boundaries correspond to individual switches in methods.c.
    copy=[];bits=[];submit=[];sync=[];api=[];check=[]
    for m in methods:
        copy += [f'if (kind == ASTER_DEVICE_{m.kind.upper()}) {{']
        for suffix,mask in (('', 'async'),('_sync','sync')):
            f=m.field+suffix
            copy += [f'    COPY({f});',f'    if (out->{f}) *{mask} |= UINT64_C(1) << {m.bit};']
        copy+=['}']
        bits += [f'case {m.symbol}: return kind == ASTER_DEVICE_{m.kind.upper()} ? {m.bit} : -1;']
        submit += [f'case {m.symbol}: return p->ops.{m.field}(p->context, h, id, '+', '.join(call_values(m,False))+');']
        sync += [f'case {m.symbol}:',f'    st = p->ops.{m.field}_sync(p->context, h, '+', '.join(call_values(m,True))+');']
        if m.result == 'written':
            sync += ['    if (st == ASTER_OK && count > UINT32_MAX) return ASTER_LIMIT;', '    r->value = (uint32_t)count;']
        elif m.result in ('bytes','duplex','exact'):
            sync+=['    r->length = count;']
        sync+=['    return st;']
        if m.result=='written':
            check += [f'case {m.symbol}: return value <= c->length ? ASTER_OK : ASTER_LIMIT;']
        elif m.result in ('exact','duplex'):
            check += [f'case {m.symbol}: return length == c->result_capacity ? ASTER_OK : ASTER_IO;']
        elif m.cname=='gpio_read':
            check += ['case ASTER_GPIO_READ: return value <= 1 ? ASTER_OK : ASTER_INVALID;']
        for s in (False,True): api += facade(m,s)
    # Reject a populated legacy slot on the wrong kind, as required by ABI v3.
    for m in LEGACY:
        copy += [f'if (kind != ASTER_DEVICE_{m.kind.upper()} && (PRESENT({m.field}) || PRESENT({m.field}_sync))) return ASTER_INVALID;']
    product_events = {k: {name: code for name,code in EVENTS.get(k,{}).items()
                          if f'{k}_{name}' in event_names} for k in kinds}
    events=[f'case {code}: return kind == ASTER_DEVICE_{k.upper()};'
            for k,event_map in product_events.items() for code in event_map.values()]
    kinds_c=[f'case ASTER_DEVICE_{k.upper()}: return true;' for k in kinds]
    for name,lines in dict(copy=copy,bits=bits,submit=submit,sync=sync,api=api,check=check,events=events,kinds=kinds_c).items():
        write(out/f'device_{name}.inc', BANNER+'\n'.join(lines)+'\n')
    js=Path(__file__).resolve().parents[1]/'src/script/device.js'
    bindings=make_js(methods,kinds,product_events)
    write(out/'device.js', js.read_text().replace('/* DEVICE_BINDINGS */',bindings))
    generate_mock(out, methods)

def make_js(methods,kinds,product_events):
    out=['const kinds = {'+', '.join(f"{KINDS[k]}: '{k}'" for k in kinds)+'};',
         'const events = '+repr({k:e for k,e in product_events.items() if e})+';',
         'function methods(kind) {','    switch (kind) {']
    for k in kinds:
        out += [f"    case '{k}': return ["]
        for m in methods:
            if m.kind!=k: continue
            args=[]; fields=[]
            for role,name in m.args:
                if role not in ('a','o'): args.append(name)
                if role=='a': fields.append('selector: opts.addressType ?? 0')
                elif role=='o': fields.append('capacity: opts.capacity ?? 256')
                else:
                    field={'s':'selector','v':'value','n':'capacity','t':'data','b':'data'}[role]
                    val=f'native(9, {name})' if role=='t' else name
                    fields.append(f'{field}: {val}')
            fields=(['...opts'] if m.legacy else ['timeout: opts.timeout'])+fields
            if m.result=='duplex':fields.append('capacity: bytes.byteLength')
            result='r => new Uint8(r.data)' if m.result in ('bytes','exact','duplex') else 'r => r.value' if m.result in ('number','written') else '() => undefined'
            fn='('+', '.join(args+['opts = {}'])+') => ({'+', '.join(fields)+'})'
            if m.cname=='kv_set':
                fn='packKeyValue'
            out += [f"        [{m.bit}, {m.op}, '{m.js}', {fn}, {result}],"]
        out+=['    ];']
    out+=['    default: return [];','    }','}']
    if any(m.cname=='kv_set' for m in methods):
        out+=['function packKeyValue(key, value, opts = {}) {',
              '    const encoded = new Uint8(native(9, key));',
              "    if (!isView(value) && !(value instanceof Buffer)) throw new TypeError('Expected binary value');",
              '    const bytes = isView(value) ? new Uint8(value.buffer, value.byteOffset, value.byteLength) : new Uint8(value);',
              "    if (!encoded.length || encoded.length + bytes.length > native(10)) throw new RangeError('KV entry exceeds payload limit');",
              '    const data = new Uint8(encoded.length + bytes.length);',
              '    data.set(encoded); data.set(bytes, encoded.length);',
              '    return {selector: encoded.length, data, timeout: opts.timeout};','}']
    return '\n'.join(out)

def generate_mock(out, methods):
    callbacks=[];install=[]
    for m in methods:
        for sync in (False,True):
            name=m.cname+('_sync' if sync else '')
            args=['void *context','void *handle']+([] if sync else ['uint64_t id'])+parameters(m,sync)
            callbacks += [f'static AsterStatus mock_{name}('+', '.join(args)+')','{','    '+call_initializer(m)]
            if sync:
                result='output' if m.result in ('exact','bytes','duplex') else 'NULL'
                callbacks += ['    (void)context;', '    AsterDeviceSyncResult r = {0};',
                              f'    AsterStatus status = execute(handle, &call, {result}, &r);']
                if m.result=='number': callbacks+=['    *value = r.value;']
                elif m.result=='written': callbacks+=['    *count = r.value;']
                elif m.result!='void': callbacks+=['    *count = r.length;']
                callbacks+=['    return status;']
            else: callbacks+=['    return submitted(context, handle, id, &call);']
            callbacks+=['}']
            field=m.field+('_sync' if sync else '')
            install+=[f'if (kind == ASTER_DEVICE_{m.kind.upper()}) ops.{field} = mock_{name};']
    write(out/'device_mock_callbacks.inc',BANNER+'\n'.join(callbacks)+'\n')
    write(out/'device_mock_install.inc',BANNER+'\n'.join(install)+'\n')

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('action',choices=('public','cmake','build','check'))
    parser.add_argument('output',type=Path)
    parser.add_argument('--kinds',nargs='*',default=[])
    parser.add_argument('--methods',nargs='*',default=[])
    parser.add_argument('--events',nargs='*',default=[])
    args=parser.parse_args()
    if args.action=='public':write(args.output,public_header())
    elif args.action=='check':
        if args.output.read_text()!=public_header():raise SystemExit('Device public header is stale')
    elif args.action=='cmake':
        lines=['set(aster_device_kinds '+' '.join(KINDS)+')']
        for k in KINDS:
            lines.append(f'set(aster_device_{k}_events '+ ' '.join(EVENTS.get(k,{})) +')')
            lines.append(f'set(aster_device_{k}_methods '+' '.join(m.name for m in METHODS if m.kind==k)+')')
        write(args.output,'\n'.join(lines)+'\n')
    else:generate(args.output,set(args.methods),args.kinds,set(args.events))
