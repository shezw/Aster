/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
let tick = 0;
setInterval(() => {
    ++tick;
    document.getElementById('temperature').textContent = (23.4 + (tick % 6) / 10).toFixed(1) + ' °C';
    document.getElementById('live-bar').style.height = (32 + tick % 24) + 'px';
    document.getElementById('updated').textContent = 'Live reading ' + tick + ' · All sensors connected';
}, 250);
