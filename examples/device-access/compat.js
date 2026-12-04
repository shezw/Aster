/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
// Framework-independent capability detection, safe on older firmware.
export function deviceAPI(root = globalThis) {
    const api = root.aster && root.aster.device;
    if (!api || typeof api.open !== 'function') throw new Error('Firmware lacks Device Access');
    return api;
}
export function writeUART(device, bytes, {allowBlocking = false, ...options} = {}) {
    if (device && typeof device.write === 'function') return device.write(bytes, options);
    if (allowBlocking && device && typeof device.writeSync === 'function') {
        try { return Promise.resolve(device.writeSync(bytes, options)); }
        catch (error) { return Promise.reject(error); }
    }
    return Promise.reject(new Error('Firmware lacks a permitted UART write method'));
}
