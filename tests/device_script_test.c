/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/device_mock.h"
#include "aster/script.h"
#include "test_memory.h"
static size_t errors;
static bool injecting;
static void log_message(void *context,bool error,const char *message,size_t length)
{(void)context;if(error){++errors;if(!injecting)fprintf(stderr,"%.*s\n",(int)length,message);}}
static void evaluate(AsterScript *s,const char *code)
{OK(aster_script_evaluate(s,code,strlen(code),"device-test.js",false));}
static void pump(Aster *a){for(int i=0;i<4;++i)OK(aster_pump(a,100,NULL));CHECK(!errors);}
typedef struct {Aster *owner;uint32_t pin;} Mixed;
static AsterStatus mixed_open(void *opaque,Aster *a,void **out){Mixed *m=opaque;m->owner=a;*out=m;return ASTER_OK;}
static void mixed_close(void *ctx,void *handle){CHECK(ctx==handle);}
static void mixed_cancel(void *ctx,void *handle,uint64_t id){(void)ctx;(void)handle;(void)id;}
static AsterStatus mixed_read(void *ctx,void *handle,uint64_t id,uint32_t pin,uint64_t timeout)
{(void)timeout;CHECK(ctx==handle && pin==0);Mixed *m=ctx;return aster_device_complete(m->owner,id,ASTER_OK,m->pin,NULL,0);}
static AsterStatus mixed_write(void *ctx,void *handle,uint32_t pin,uint32_t value,uint64_t timeout)
{(void)timeout;CHECK(ctx==handle && pin==0);((Mixed *)ctx)->pin=value;return ASTER_OK;}
static void mixed_register(Aster *a,Mixed *m)
{
    AsterDeviceOps ops=ASTER_DEVICE_OPS_INIT;ops.open=mixed_open;ops.close=mixed_close;ops.cancel=mixed_cancel;
    ops.gpio_read=mixed_read;ops.gpio_write_sync=mixed_write;
    uint64_t wide=UINT64_MAX;const unsigned char binary[]={0,255,3};
    AsterDeviceField fields[]={
        {100,999,5,"write",3,binary}, {101,ASTER_DEVICE_STRING,9,"__proto__",4,"safe"},
        {102,ASTER_DEVICE_U64,4,"wide",8,&wide}, {103,ASTER_DEVICE_STRING,5,"label",6,"\xe4\xb8\xad\xe6\x96\x87"}};
    AsterDeviceDescriptor d=ASTER_DEVICE_DESCRIPTOR_INIT;d.name="gpio.mixed";d.name_len=10;
    d.kind=ASTER_DEVICE_GPIO;d.ops=&ops;d.context=m;d.information=ASTER_DEVICE_FIELDS(fields);
    OK(aster_device_register(a,&d));
}
int main(void)
{
    for(unsigned iteration=0;iteration<100;++iteration){
        TestMemory m={0};Aster *a=test_instance(&m);AsterDocument *doc;AsterScript *s;
        OK(aster_device_mock_register(a,"uart.a",ASTER_DEVICE_UART,0));
        OK(aster_device_mock_register(a,"uart.b",ASTER_DEVICE_UART,0));
        OK(aster_device_mock_register(a,"wlan.main",ASTER_DEVICE_WLAN,0));
        OK(aster_device_mock_register(a,"wlan.other",ASTER_DEVICE_WLAN,0));
        OK(aster_document_create(a,&doc));AsterScriptConfig config={.stack_limit=1048576,.log=log_message};OK(aster_script_create(doc,&config,&s));
        Mixed mixed={0};mixed_register(a,&mixed);
        evaluate(s,"function assert(v) {if(!v) throw new Error('device state assertion');}"
            "assert(aster.device.apiVersion === 3); globalThis.wlan = aster.device.open('wlan.main');"
            "globalThis.other = aster.device.open('wlan.other'); globalThis.changes = 0;"
            "assert(wlan.info.values.driver === 'aster.mock' && typeof wlan.connectSync === 'function' && typeof wlan.connect === 'function');"
            "assert(typeof wlan.info.registrationId === 'bigint' && Object.isFrozen(wlan.info));"
            "assert(aster.device.list().find(x => x.name === wlan.name).registrationId === wlan.info.registrationId);"
            "globalThis.before = wlan.state; assert(!before.values.connected && Object.isFrozen(before.values));"
            "wlan.subscribe('statechange', s => {changes++; assert(s.revision === wlan.state.revision && s.values.connected);});"
            "for(let i = 0; i < 1000; i++) wlan.connectSync('AsterLab');"
            "assert(changes === 0 && wlan.state.values.connected && !before.values.connected && !other.state.values.connected);"
            "assert(wlan.state.values.ssid === 'AsterLab' && wlan.state.values.rssi === -42 && wlan.state.values.ipv4 === '192.0.2.2');");
        evaluate(s,"globalThis.mixed = aster.device.open('gpio.mixed'); globalThis.mixedDone = false;"
            "assert(typeof mixed.read === 'function' && typeof mixed.writeSync === 'function');"
            "assert(typeof mixed.readSync === 'undefined' && typeof mixed.write === 'undefined' && !('call' in mixed));"
            "assert(mixed.info.values.write[1] === 255 && mixed.info.values.__proto__ === 'safe' && Object.getPrototypeOf(mixed.info.values) === null);"
            "assert(mixed.info.values.wide === 18446744073709551615n && mixed.info.fields[3].data_len === 6);"
            "mixed.writeSync(0, 1); mixed.read(0).then(v => { assert(v === 1); mixedDone = true; mixed.close(); mixed = null; });");
        pump(a);evaluate(s,"assert(changes === 1 && mixedDone); wlan.close(); other.close(); wlan = other = null;");
        evaluate(s,"(() => {const h = aster.device.open('wlan.main'); h.subscribe('statechange', () => h.state);})();");
        aster_script_collect(s);CHECK(!aster_device_stats(a).handles && !aster_device_stats(a).subscriptions);
        evaluate(s,"globalThis.external = aster.device.open('wlan.main'); globalThis.nativeChanges = 0;"
            "external.subscribe('statechange', state => {assert(state.values.rssi === -25);nativeChanges++; external.close();});");
        AsterDeviceInfo info;for(size_t i=0;;++i){OK(aster_device_info(a,i,&info));if(!strcmp(info.name,"wlan.main"))break;}
        double rssi=-25;AsterDeviceField status={4,ASTER_DEVICE_NUMBER,4,"rssi",8,&rssi};
        OK(aster_device_publish(a,info.registration_id,(AsterDeviceFields){&status,1,sizeof(status)}));pump(a);
        evaluate(s,"assert(nativeChanges === 1); external = null;"
            "(() => {const h = aster.device.open('uart.a'); let closed = false;"
            "try {h.writeSync(new Uint8Array(0), {timeout:{valueOf(){h.close(); return 0;}}});} catch(e) {closed = e.code === 9;} assert(closed);})();");
        evaluate(s,"globalThis.result = ''; globalThis.a = aster.device.open('uart.a');"
            "globalThis.b = aster.device.open('uart.b'); assert(typeof a.write === 'function' && typeof a.call === 'undefined');"
            "a.subscribe('data', e => { result += e.data.join(','); });"
            "a.write(new Uint8Array([0,1,2,3]).subarray(1,3)).then(() => {result += 'done';});");
        pump(a);evaluate(s,"if (result !== '1,2done') throw new Error(result);");
        evaluate(s,"globalThis.removed = false; a.write().catch(e => {removed = e.code === aster.device.errors.CLOSED;});");
        OK(aster_device_unregister(a,"uart.a"));pump(a);evaluate(s,"if (!removed) throw new Error('removal did not reject');");
        OK(aster_device_mock_register(a,"uart.a",ASTER_DEVICE_UART,0));
        evaluate(s,"a.write().then(() => {throw new Error('stale handle revived');}, e => {if(e.code !== 9) throw e;}); a.close(); b.close(); a = b = null;");
        pump(a);aster_script_collect(s);CHECK(!aster_device_stats(a).handles && !aster_device_stats(a).subscriptions);
        /* A callback -> wrapper -> native handle cycle must be visible to GC. */
        evaluate(s,"(() => {const h = aster.device.open('uart.a'); h.subscribe('data', () => h.name);})();");
        aster_script_collect(s);CHECK(!aster_device_stats(a).handles && !aster_device_stats(a).subscriptions);
        evaluate(s,"globalThis.pending = aster.device.open('uart.b'); pending.write(new Uint8Array([9])); pending.subscribe('data', () => {});");
        OK(aster_script_destroy(s));CHECK(!aster_device_stats(a).handles && !aster_device_stats(a).requests && !aster_device_stats(a).subscriptions);
        pump(a);OK(aster_destroy(a));CHECK(!m.blocks && !m.bytes);
    }
    for(size_t offset=1;offset<=256;++offset){
        TestMemory m={0};Aster *a=test_instance(&m);AsterDocument *doc;AsterScript *s;
        OK(aster_device_mock_register(a,"uart.a",ASTER_DEVICE_UART,0));OK(aster_document_create(a,&doc));
        AsterScriptConfig config={.stack_limit=1048576,.log=log_message};OK(aster_script_create(doc,&config,&s));
        evaluate(s,"globalThis.h = aster.device.open('uart.a'); function attempt() {"
            "aster.device.list(); h.state; h.writeSync(new Uint8Array([3]), {capacity:8}); "
            "h.subscribe('statechange', () => h.state); h.subscribe('data', () => {}); return h.write(new Uint8Array([1,2]), {capacity:2}).catch(() => {}); }");
        injecting=true;m.fail_at=m.calls+offset;const char *code="attempt()";
        AsterStatus status=aster_script_evaluate(s,code,strlen(code),"device-oom.js",false);m.fail_at=0;injecting=false;
        CHECK(status==ASTER_OK || status==ASTER_NOMEM || status==ASTER_INVALID);
        errors=0;pump(a);OK(aster_script_destroy(s));
        CHECK(!aster_device_stats(a).handles && !aster_device_stats(a).requests && !aster_device_stats(a).subscriptions);
        OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    }
    puts("device script: binary views, two UARTs, removal, stale handles, subscription GC, pending teardown; identity/state + synchronous I/O + 1000 coalesced WLAN updates, 100 cycles + 256 allocation-failure positions passed");return 0;
}
