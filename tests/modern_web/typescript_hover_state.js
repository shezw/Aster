/* Aster | Observe the edited token and the editor's visible hover card | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(() => {
    const line = document.querySelector('#monaco-editor-embed .view-line');
    let target = null;
    for (const span of line?.querySelectorAll('span') || []) {
        const text = span.firstChild;
        if (text?.nodeType !== 3) continue;
        const at = text.data.indexOf('x');
        if (at < 0) continue;
        const range = document.createRange();
        range.setStart(text, at);
        range.setEnd(text, at + 1);
        const r = range.getBoundingClientRect();
        if (r.width && r.height) target = [r.x + r.width/2, r.y + r.height/2];
    }
    const cards = [...document.querySelectorAll('.monaco-hover')].filter(e => {
        const b = e.getBoundingClientRect(), s = getComputedStyle(e);
        return b.width && b.height && b.bottom > 0 && b.y < innerHeight &&
            s.visibility !== 'hidden' && s.display !== 'none';
    });
    return {target, cards:cards.map(e=>e.innerText), rects:cards.map(e=>{const b=e.getBoundingClientRect();return [b.x,b.y,b.width,b.height];})};
})()
