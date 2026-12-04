/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
const result = {
    flex: CSS.supports('display', 'flex'),
    grid: CSS.supports('display: grid'),
    selectors: CSS.supports('selector(#panel > :is(span, .item))'),
    display: getComputedStyle(document.getElementById('panel')).display,
    background: getComputedStyle(document.getElementById('panel')).backgroundColor
};
document.getElementById('result').textContent = result.display;
console.log(JSON.stringify(result));
