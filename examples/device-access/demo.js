/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import {deviceAPI, writeUART} from './compat.js';
const api = deviceAPI();
const log = message => {
    console.log(message);
    document.querySelector('#log').textContent += message + '\n';
};
const bytes = data => Array.from(data).join(',');
const assert = (condition, message) => { if (!condition) throw new Error(message); };
const handles = [];
const open = name => { const device = api.open(name); handles.push(device); return device; };
try {
    log('Registered: ' + api.list().map(device => device.name).join(', '));
    const wlan = open('wlan.main');
    log('Driver: ' + wlan.info.values.driver + ', model: ' + wlan.info.values.model + ', id: ' + wlan.name);
    assert(typeof wlan.connectSync === 'function' && typeof wlan.connect === 'function', 'Simulator must declare both I/O modes');
    const before = wlan.state;
    const stopState = wlan.subscribe('statechange', snapshot => {
        log('WLAN: ' + snapshot.values.link + ', SSID: ' + snapshot.values.ssid + ', RSSI: ' + snapshot.values.rssi);
    });
    // Mock WLAN accepts AsterLab; real firmware provides its own typed methods
    // and publishes SDK state changes independently of JS.
    await wlan.connect('AsterLab');
    assert(wlan.state.values.connected && wlan.state.values.ipv4 === '192.0.2.2', 'WLAN state missing');
    assert(!before.values.connected, 'A retained snapshot must stay unchanged');
    stopState();
    const gpio = open('gpio.panel');
    gpio.writeSync(2, 1);
    assert(gpio.readSync(2) === 1, 'Synchronous GPIO read failed');
    const stopGPIO = gpio.subscribe('change', event => log('GPIO ' + event.data[0] + ' = ' + event.value));
    await gpio.write(3, 1);
    const pin = await gpio.read(3);
    assert(pin === 1, 'GPIO state was not retained');
    stopGPIO();

    const debug = open('uart.debug'), sensor = open('uart.sensor');
    let debugBytes = '', sensorBytes = '';
    const stopDebug = debug.subscribe('data', event => { debugBytes = bytes(event.data); log('debug: ' + debugBytes); });
    const stopSensor = sensor.subscribe('data', event => { sensorBytes = bytes(event.data); log('sensor: ' + sensorBytes); });
    await Promise.all([
        writeUART(debug, new Uint8Array([1, 2, 3])),
        sensor.write(new Uint8Array([8, 9]))
    ]);
    assert(debugBytes === '1,2,3' && sensorBytes === '8,9', 'UART instances crossed');
    stopDebug(); stopSensor();

    const ble = open('ble.main');
    let peer = null, notification = '';
    const stopScan = ble.subscribe('advertisement', event => {
        peer = event.data.slice(0, 6);
        log('BLE peer: ' + bytes(peer) + ', RSSI ' + new Int8Array(event.data.buffer)[7]);
    });
    await ble.scan();
    assert(peer !== null, 'BLE scan produced no peer');
    stopScan();
    await ble.connect(peer, {addressType: 0});
    const stopNotify = ble.subscribe('notification', event => { notification = bytes(event.data); log('GATT notification: ' + notification); });
    const battery = await ble.readCharacteristic(0x25, {capacity: 128});
    assert(battery[0] === 50, 'Unexpected initial GATT value');
    await ble.writeCharacteristic(0x25, new Uint8Array([73]));
    assert(notification === '73', 'GATT notification missing');
    stopNotify(); await ble.disconnect();

    const request = sensor.write(new Uint8Array([255]));
    assert(request.cancel(), 'Cancellation was not accepted');
    await request.then(() => { throw new Error('Cancelled request resolved'); }, error => {
        assert(error.name === 'DeviceError' && error.code === aster.device.errors.CANCELLED, 'Unexpected cancellation');
        log('Cancellation: ' + error.message);
    });
    let absent = false, blocked = false;
    try { deviceAPI({}); } catch (_) { absent = true; }
    await writeUART({writeSync: () => 3}, new Uint8Array(3)).catch(() => { blocked = true; });
    assert(absent && blocked, 'Old firmware fallback must be explicit');
    assert(await writeUART({writeSync: () => 3}, new Uint8Array(3), {allowBlocking: true}) === 3, 'Explicit sync fallback failed');
    assert(await writeUART({write: () => Promise.resolve(2)}, new Uint8Array(2)) === 2, 'Async-only firmware failed');
    log('DEVICE_DEMO_PASS');
} finally {
    for (const device of handles) device.close();
}
