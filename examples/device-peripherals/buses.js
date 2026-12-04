/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
// EEPROM register read with a repeated START, and SPI loopback. Optional parts
// are discovered separately so this module can run on a reduced firmware.
export async function readBoardBuses(api) {
    const values = {};
    for (const info of api.list()) {
        if (info.values.driver !== 'aster.mock') continue;
        if (info.kind !== 'i2c' && info.kind !== 'spi') continue;
        const port = api.open(info.name);
        try {
            if (typeof port.transfer !== 'function') continue;
            const bytes = info.kind === 'i2c'
                ? await port.transfer(0x50, new Uint8Array([0]), 2, { timeout: 50 })
                : await port.transfer(0, new Uint8Array([0x12, 0x34]), { timeout: 50 });
            values[info.name] = Array.from(bytes);
        } finally {
            port.close();
        }
    }
    return values;
}
