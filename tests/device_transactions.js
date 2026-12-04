/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const check = (ok, note) => { if (!ok) throw new Error(note); };
const eq = (got, bytes) => check(got instanceof Uint8Array && String(got) === String(bytes), 'bytes: ' + got);
const u8 = (...bytes) => new Uint8Array(bytes);
async function testProduct() {
    const api = aster.device;
    const list = api.list();
    check(String([...new Set(list.map(i => i.kind))].sort()) === String(Object.keys(expected).sort()), 'registered kinds');
    for (const info of list) {
        const d = api.open(info.name);
        try {
            for (const name of allNames[d.kind]) {
                for (const suffix of ['', 'Sync']) {
                    check((typeof d[name + suffix] === 'function') === expected[d.kind].includes(name),
                        d.kind + '.' + name + suffix);
                }
            }
            for (const name of eventNames[d.kind] || []) {
                let subscribed = false;
                try { const stop = d.subscribe(name, () => {}); stop(); subscribed = true; }
                catch (error) { if (!(error instanceof TypeError)) throw error; }
                check(subscribed === activeEvents[d.kind].includes(name), d.kind + ' event ' + name);
            }
            switch (d.kind) {
            case 'gpio':
                if (d.write && d.readSync) { await d.write(2, 1); check(d.readSync(2) === 1, 'GPIO'); }
                break;
            case 'uart':
                if (d.write && d.readSync) { await d.write(u8(1, 2)); eq(d.readSync(1), [1]); eq(d.readSync(4), [2]); }
                if (d.write && d.readSync && activeEvents.uart.includes('error')) {
                    let dropped;
                    const stop = d.subscribe('error', event => { dropped = event.value; });
                    check(await d.write(new Uint8Array(300)) === 300, 'independent UART TX');
                    stop(); check(dropped === 44 && d.readSync(300).length === 256, 'UART RX overrun');
                }
                break;
            case 'ble':
                if (!d.connect) break;
                await d.connect(u8(0xc0, 0, 0, 0, 0, 1));
                if (d.discoverServices) eq(await d.discoverServices(20), [1, 0, 2, 15, 24]);
                if (d.discoverCharacteristicsSync) eq(d.discoverCharacteristicsSync(1, 20), [37, 0, 2, 25, 42]);
                if (d.pair) await d.pair();
                if (d.disconnectSync) d.disconnectSync();
                break;
            case 'wlan':
                if (d.setCredentialsSync) d.setCredentialsSync('example-key');
                if (d.startAP && d.stopAPSync) {
                    await d.startAP('test', 6); check(d.state.values.link === 'ap', 'AP');
                    d.stopAPSync(); check(!d.state.values.connected, 'stop AP');
                }
                break;
            case 'i2c':
                if (d.scanSync) eq(d.scanSync(10), [80, 0]);
                if (d.write && d.transferSync) {
                    check(await d.write(0x50, u8(3, 17, 18)) === 3, 'I²C write count');
                    eq(d.transferSync(0x50, u8(3), 2), [17, 18]);
                }
                if (d.transfer) {
                    let invalid = false;
                    try { await d.transfer(1024, u8(), 1); } catch (e) { invalid = e.code === api.errors.INVALID; }
                    check(invalid, 'I²C address bounds');
                }
                break;
            case 'spi':
                if (d.transfer) eq(await d.transfer(0, u8(9, 7, 4).subarray(1)), [7, 4]);
                break;
            case 'pwm':
                if (d.setDutySync) {
                    d.setDutySync(0, 700);
                    let invalid = false;
                    try { d.setDutySync(0, 1001); } catch (e) { invalid = e.code === api.errors.INVALID; }
                    check(invalid, 'PWM bounds');
                }
                break;
            case 'adc':
                if (d.read) check(await d.read(2) === 102, 'ADC');
                if (d.startSampling && activeEvents.adc.includes('sample')) {
                    let sample;
                    const unsubscribe = d.subscribe('sample', e => { sample = e.data; });
                    await d.startSampling(2, 100); unsubscribe(); eq(sample, [102, 0]);
                }
                break;
            case 'dac':
                if (d.configureSync) d.configureSync(0, 12);
                if (d.write) await d.write(0, 0xabc);
                break;
            case 'can':
                if (d.start && d.writeSync && d.read) {
                    await d.start(); d.writeSync(0x3ab, 0, u8(42));
                    eq(await d.read(16), [0xab, 3, 0, 0, 0, 1, 42]);
                }
                break;
            case 'block':
                if (d.writeBlocks && d.readBlocksSync) {
                    const block = new Uint8Array(16).fill(97);
                    check(await d.writeBlocks(1, block) === 16, 'block write count');
                    eq(d.readBlocksSync(1, 16), block);
                    if (d.eraseSync) { d.eraseSync(1, 1); eq(d.readBlocksSync(1, 16), new Uint8Array(16)); }
                }
                break;
            case 'kv':
                if (d.set && d.getSync) {
                    await d.set('温度', u8(0, 255)); await d.set('second', u8(3));
                    eq(d.getSync('温度', 3), [0, 255]); eq(d.getSync('second', 2), [3]);
                    if (d.remove) { await d.remove('温度'); eq(d.getSync('second', 2), [3]); }
                }
                break;
            case 'sensor':
                if (d.read) eq(await d.read(0, 8), [0, 0]);
                break;
            case 'power':
                if (d.setOutput && d.readSync) { await d.setOutput(1, 1); check(d.readSync(1) === 1, 'power'); }
                break;
            }
        } finally { d.close(); }
    }
    console.log('PROFILE_PASS');
}
testProduct().catch(e => console.error(e.stack || String(e)));
