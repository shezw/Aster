/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
function fixture(t, html) {
    const root = document.createElement('div');
    root.innerHTML = html;
    document.body.appendChild(root);
    t.add_cleanup(() => root.remove());
    return root;
}

test(t => {
    const bar = fixture(t, '<progress>Waiting</progress>').firstChild;
    assert_true(bar instanceof HTMLProgressElement);
    assert_equals(Object.prototype.toString.call(bar), '[object HTMLProgressElement]');
    assert_equals(bar.value, 0);
    assert_equals(bar.position, -1);
    assert_equals(bar.max, 1);
    assert_true(bar.matches(':indeterminate'));
    bar.max = 20;
    assert_equals(bar.position, -1);
    bar.value = bar.value;
    assert_equals(bar.getAttribute('value'), '0');
    assert_equals(bar.position, 0);
    assert_false(bar.matches(':indeterminate'));
    bar.value = 5;
    assert_equals(bar.position, 0.25);
    bar.value = 25;
    assert_equals(bar.value, 20);
    assert_equals(bar.getAttribute('value'), '25');
    bar.max = 0;
    assert_equals(bar.max, 20);
    bar.value = -3;
    assert_equals(bar.value, 0);
    bar.removeAttribute('value');
    assert_equals(bar.position, -1);
    assert_throws_js(TypeError, () => { bar.max = Infinity; });
    assert_throws_js(TypeError, () => { bar.value = NaN; });
    assert_throws_js(TypeError, () => Object.getOwnPropertyDescriptor(HTMLProgressElement.prototype,'value').get.call(document.body));
}, 'progress maps raw attributes to current value, maximum and determinate state');

test(t => {
    const bar = fixture(t, '<progress max="1e2px" value=" +.5e2remaining">fallback</progress>').firstChild;
    assert_equals(bar.value, 50);
    assert_equals(bar.position, 0.5);
    for (const invalid of ['', 'NaN', 'Infinity', '1e309', '\v5']) {
        bar.setAttribute('value', invalid);
        assert_equals(bar.position, 0, JSON.stringify(invalid));
        assert_false(bar.matches(':indeterminate'));
    }
    bar.setAttribute('value','0.25');
    bar.setAttribute('max','-1');
    assert_equals(bar.max, 1);
    assert_equals(bar.position, 0.25);
}, 'progress uses HTML floating-point parsing and keeps invalid present values determinate');

test(t => {
    const host = fixture(t, '<label for=progressA></label><label><progress id=progressA></progress></label>');
    const outer = host.firstChild, inner = host.lastChild, bar = inner.firstChild;
    const labels = bar.labels;
    assert_true(labels instanceof NodeList);
    assert_equals(bar.labels, labels);
    assert_array_equals(Array.from(labels), [outer, inner]);
    assert_equals(outer.control, bar);
    bar.id = 'progressB';
    assert_array_equals(Array.from(labels), [inner]);
    bar.remove();
    assert_equals(labels.length, 0);
    outer.appendChild(bar);
    outer.removeAttribute('for');
    assert_equals(labels[0], outer);
}, 'progress labels remain live across ID changes and reparenting');

test(t => {
    const bar = fixture(t, '<progress></progress>').firstChild;
    bar.value = -3;
    assert_equals(bar.value, 0);
    assert_equals(bar.getAttribute('value'), '-3', 'raw value attribute');
}, 'progress setter reflects the supplied finite value before the getter clamps it');

test(t => {
    const host = fixture(t, '<label for=detachedP></label><label><progress id=detachedP></progress></label>');
    const bar = host.lastChild.firstChild, labels = bar.labels;
    host.remove();
    assert_equals(labels.length, 2, 'labels in same detached tree');
    assert_equals(labels[0], host.firstChild);
    assert_equals(labels[1], host.lastChild);
}, 'progress associations remain in the same tree after the subtree is detached');
