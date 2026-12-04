/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Synchronous WPT assertion transport. No tested DOM/CSS API is substituted.
 * Tests requiring WPT async/browser infrastructure need a separate runner. */
globalThis.__wptResults = [];
// Label formatting only; no tested DOM behavior is replaced.
globalThis.format_value = value => JSON.stringify(value) ?? String(value);
globalThis.setup = callback => { if (typeof callback === 'function') callback(); };
globalThis.assert_class_string = (value, expected, message='') => assert_equals(Object.prototype.toString.call(value),'[object '+expected+']',message);
globalThis.test = (callback, name = 'unnamed synchronous test') => {
    const cleanup=[]; const context={name,add_cleanup(fn){cleanup.push(fn);},
        unreached_func(message){return ()=>assert_unreached(message);}}; let result={name,passed:true};
    try { callback.call(context,context); }
    catch (error) { result={name,passed:false,error:String(error),stack:error.stack}; }
    finally { for(const fn of cleanup.reverse()) try { fn(); } catch(error) { result={name,passed:false,error:String(error),stack:error.stack}; } }
    __wptResults.push(result);
};
globalThis.assert_true = (value, message = '') => { if (value !== true) throw Error(message + ': expected true, got ' + value); };
globalThis.assert_false = (value, message = '') => { if (value !== false) throw Error(message + ': expected false, got ' + value); };
globalThis.assert_equals = (actual, expected, message = '') => {
    if (!Object.is(actual, expected)) throw Error(message + ': expected ' + String(expected) + ', got ' + String(actual));
};
globalThis.assert_not_equals = (actual, expected, message = '') => {
    if (Object.is(actual, expected)) throw Error(message + ': expected different values');
};
globalThis.assert_own_property = (value, key, message = '') => {
    assert_true(Object.prototype.hasOwnProperty.call(value,key),message+' missing own '+String(key));
};
globalThis.assert_array_equals = (actual, expected, message = '') => {
    assert_equals(actual.length, expected.length, message + ' length');
    for (let i = 0; i < expected.length; ++i) assert_equals(actual[i], expected[i], message + ' [' + i + ']');
};
globalThis.assert_throws_js = (constructor, callback, message = '') => {
    try { callback(); } catch (error) { assert_true(error instanceof constructor, message + ': ' + error); return; }
    throw Error(message + ': expected exception');
};
globalThis.assert_throws_exactly = (expected, callback, message = '') => {
    try { callback(); } catch (actual) { return assert_equals(actual,expected,message); }
    throw Error(message + ': expected exception');
};
globalThis.assert_throws_dom = (name, constructor, callback, message = '') => {
    const legacy={INDEX_SIZE_ERR:'IndexSizeError',HIERARCHY_REQUEST_ERR:'HierarchyRequestError',WRONG_DOCUMENT_ERR:'WrongDocumentError',
        INVALID_CHARACTER_ERR:'InvalidCharacterError',NO_MODIFICATION_ALLOWED_ERR:'NoModificationAllowedError',NOT_FOUND_ERR:'NotFoundError',
        NOT_SUPPORTED_ERR:'NotSupportedError',INVALID_STATE_ERR:'InvalidStateError',SYNTAX_ERR:'SyntaxError',INVALID_MODIFICATION_ERR:'InvalidModificationError',
        NAMESPACE_ERR:'NamespaceError',INUSE_ATTRIBUTE_ERR:'InUseAttributeError',INVALID_ACCESS_ERR:'InvalidAccessError',TYPE_MISMATCH_ERR:'TypeMismatchError',SECURITY_ERR:'SecurityError',
        NETWORK_ERR:'NetworkError',ABORT_ERR:'AbortError',URL_MISMATCH_ERR:'URLMismatchError',QUOTA_EXCEEDED_ERR:'QuotaExceededError',
        TIMEOUT_ERR:'TimeoutError',INVALID_NODE_TYPE_ERR:'InvalidNodeTypeError',DATA_CLONE_ERR:'DataCloneError'};
    name=legacy[name] || name;
    if (typeof callback !== 'function') { message = callback || ''; callback = constructor; constructor = DOMException; }
    try { callback(); } catch (error) {
        assert_true(error instanceof constructor, message + ': expected DOMException, got ' + error);
        assert_equals(error.name, name, message); return;
    }
    throw Error(message + ': expected ' + name);
};
globalThis.assert_unreached = (message = '') => { throw Error(message + ': unreachable'); };
globalThis.assert_any = (assertion, actual, expected, ...rest) => {
    let failure; for(const value of expected) try { assertion(actual,value,...rest); return; } catch(error) { failure=error; }
    throw failure || Error('No allowed expectation');
};
globalThis.assert_object_equals = (actual, expected, message='') => {
    if (actual === null || expected === null || typeof actual !== 'object' || typeof expected !== 'object') return assert_equals(actual,expected,message);
    assert_array_equals(Object.keys(actual).sort(),Object.keys(expected).sort(),message+' keys');
    for(const key of Object.keys(expected)) assert_object_equals(actual[key],expected[key],message+'.'+key);
};

globalThis.assert_in_array = (actual, expected, message='') => {
    if (!expected.includes(actual)) throw Error(message+': '+actual+' not in '+JSON.stringify(expected));
};

globalThis.assert_greater_than_equal = (actual, expected, message='') => {
    if (!(actual >= expected)) throw Error(message+': expected >= '+expected+', got '+actual);
};
globalThis.assert_approx_equals = (actual, expected, epsilon, message='') => {
    if (!(Math.abs(actual-expected) <= epsilon)) throw Error(message+': expected '+expected+' +/- '+epsilon+', got '+actual);
};
