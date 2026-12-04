/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import { readBoardBuses } from './buses.js';

async function run() {
    const api = globalThis.aster?.device;
    const list = api?.list() ?? [];
    const report = list.map(info => info.name + ' (' + info.kind + ')');
    if (api) {
        const values = await readBoardBuses(api);
        for (const name of Object.keys(values)) report.push(name + ' → ' + values[name].join(', '));
    }
    document.querySelector('#devices').textContent = report.join('\n') || '当前没有注册设备';
    console.log('PERIPHERALS_READY', report.length);
}
run().catch(error => console.error(String(error)));
