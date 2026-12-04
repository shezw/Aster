/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
// Same constructor, code, name, requested and quota checks as testharness.js
// for the callback form used by WebCryptoAPI/getRandomValues.any.js.
globalThis.assert_throws_quotaexceedederror = (callback, requested, quota, message) => {
    let thrown;
    try { callback(); } catch (error) { thrown = error; }
    assert_true(typeof thrown === 'object' && thrown !== null, message);
    assert_equals(thrown.name, 'QuotaExceededError', message);
    assert_equals(thrown.code, 22, message);
    assert_equals(thrown.requested, requested, message);
    assert_equals(thrown.quota, quota, message);
    assert_equals(thrown.constructor, globalThis.QuotaExceededError, message);
};
