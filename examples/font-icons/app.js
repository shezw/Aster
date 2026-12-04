/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
let dark = false;
let cff = false;
document.getElementById('theme').onclick = () => {
  dark = !dark;
  document.body.className = dark ? 'dark' : '';
};
document.getElementById('format').onclick = () => {
  cff = !cff;
  document.getElementById('sample').className = 'symbol ' + (cff ? 'otf' : 'ttf');
  document.getElementById('status').textContent = cff ? 'OpenType CFF selected' : 'TrueType selected';
};
let attempts = 0;
function verify() {
  const widths = ['ttf', 'otf', 'split', 'generated'].map(id => document.getElementById(id).getBoundingClientRect().width);
  if (widths[0] !== 48 || widths[1] !== 48 || widths[2] !== 96 || widths[3] !== 96) {
    if (++attempts < 120) { setTimeout(verify, 16); return; }
    globalThis.__wptResults = [{ error: 'font geometry', widths }];
    globalThis.__wptFinished = true;
    throw Error('Application font geometry: ' + widths.join(','));
  }
  document.getElementById('status').textContent = 'TTF / OTF loaded · ligatures, ranges and CSS pseudo icons verified';
  globalThis.__wptResults = [{ widths, family: getComputedStyle(document.getElementById('ttf')).fontFamily }];
  globalThis.__wptFinished = true;
  console.log('FONT_ICONS_PASS');
}
setTimeout(verify, 16);
