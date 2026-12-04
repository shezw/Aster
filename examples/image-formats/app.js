/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
function loaded(image) {
  return new Promise((resolve, reject) => {
    if (image.complete && image.naturalWidth) { resolve(image); return; }
    image.onload = () => resolve(image);
    image.onerror = () => reject(Error('Image failed: ' + image.src));
  });
}
function check(value, message) { if (!value) throw Error(message); }
let switched = false;
document.getElementById('swap').onclick = () => {
  const image = document.getElementById('baseline');
  switched = !switched;
  image.src = switched ? 'progressive.jpg' : 'baseline.jpg';
  document.getElementById('result').textContent = switched ? 'Progressive selected' : 'Baseline selected';
};
Promise.all(Array.from(document.querySelectorAll('.sample img'), loaded)).then(images => {
  for (const image of images) {
    const expected = image.id === 'png' ? [256, 256] : image.id === 'rotated' ? [24, 32] : [32, 24];
    check(image.naturalWidth === expected[0] && image.naturalHeight === expected[1], image.id + ' dimensions');
  }
  return new Promise((resolve, reject) => {
    const gif = new Image();
    gif.onload = () => reject(Error('GIF unexpectedly supported'));
    gif.onerror = resolve;
    gif.src = 'image.gif';
  });
}).then(() => {
  document.getElementById('status').textContent = 'PNG / JPEG loaded · EXIF applied · GIF rejected';
  console.log('JPEG_VIEW_PASS');
}).catch(error => console.error(error.message));
