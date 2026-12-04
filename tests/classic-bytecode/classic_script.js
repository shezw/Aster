/* Aster | classic script lifecycle probe | 2026-11-22 | shezw | https://shezw.com */
(() => {
    function author() { return 'source-marker'; }
    const form = author.toString().includes('source-marker') ? 'source' : 'lines';
    const id = document.currentScript.id;
    if (!/classic_script\.js(?:\?raw)?:6\b/.test(new Error().stack)) throw Error('missing script location');
    trace.push(id + '-' + form);
    Promise.resolve().then(() => trace.push(id + '-job'));
})();
