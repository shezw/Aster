/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import { labels } from './strings.js';
const container = document.getElementById('items');
const rows = container.children;
for (const label of labels) {
    const fragment = document.getElementById('row').content.cloneNode(true);
    fragment.firstChild.textContent = label;
    container.appendChild(fragment);
}
if (rows.length !== labels.length) throw Error('Live collection did not update');
container.addEventListener('refresh', event => {
    document.getElementById('status').textContent = event.detail;
});
queueMicrotask(() => console.log('module microtask'));
setTimeout(() => {
    container.dispatchEvent(new CustomEvent('refresh', { detail: '目录和 .astp 共用应用代码' }));
    console.log('timer: ' + rows.length + ' rows');
}, 0);
console.log('module');
