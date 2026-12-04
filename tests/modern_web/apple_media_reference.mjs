/* Aster | Apple hero media and Promise rejection reference | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */

// This runs before the site's scripts and only observes events in its main document.
function installObserver() {
    if (window !== window.top) return;
    const events = [];
    for (const type of ['unhandledrejection', 'rejectionhandled']) {
        addEventListener(type, event => events.push({type, time: performance.now(),
            undefinedReason: event.reason === undefined}));
    }
    addEventListener('error', event => {
        if (event.target instanceof HTMLMediaElement || event.target instanceof HTMLSourceElement) {
            events.push({type: 'media-error', time: performance.now(),
                url: event.target.currentSrc || event.target.src});
        } else if (event instanceof ErrorEvent) {
            events.push({type: 'script-error', time: performance.now(), message: event.message});
        }
    }, true);
    window.__asterReadHero = () => {
        const hero = document.querySelector('.section-hero .inline-media');
        const visible = [];
        for (const img of hero?.querySelectorAll('picture img') ?? []) {
            if (!img.complete || !img.naturalWidth || !img.checkVisibility({opacityProperty: true, visibilityProperty: true})) continue;
            const rect = img.getBoundingClientRect();
            if (rect.bottom > 0 && rect.top < innerHeight && rect.right > 0 && rect.left < innerWidth)
                visible.push({role: img.closest('picture').className, width: rect.width, height: rect.height});
        }
        return {age: performance.now(), hero: hero?.className || '', visible, events};
    };
}

export async function observeHeroMedia(call, denied) {
    await call('Emulation.setDeviceMetricsOverride', {width: 1366, height: 768, deviceScaleFactor: 1, mobile: false});
    if (denied) {
        await call('Network.enable');
        await call('Network.setBlockedURLs', {urls: ['*/anim/hero/*']});
    }
    await call('Page.addScriptToEvaluateOnNewDocument', {source: '(' + installObserver.toString() + ')()'});
    return async () => {
        const deadline = performance.now() + 45000;
        let state;
        const role = denied ? 'static-frame' : 'end-frame';
        const settled = s => s?.visible.some(img => img.role.split(' ').includes(role) && img.width > 0 && img.height > 0);
        do {
            await new Promise(resolve => setTimeout(resolve, 250));
            const {result, exceptionDetails} = await call('Runtime.evaluate', {
                expression: 'window.__asterReadHero?.()', returnByValue: true});
            if (exceptionDetails) throw Error(exceptionDetails.text);
            state = result.value;
        } while (performance.now() < deadline && !(state?.age >= 21000 && settled(state)));
        const events = state?.events ?? [];
        const errors = events.filter(e => e.type === 'media-error' && e.url.includes('/anim/hero/'));
        const rejections = events.filter(e => e.type === 'unhandledrejection');
        const matches = denied
            ? errors.length > 0 && rejections.length === 2 &&
              rejections.every(e => e.undefinedReason && e.time >= errors[0].time)
            : errors.length === 0 && rejections.length === 0;
        const otherErrors = events.some(e => e.type === 'script-error' || e.type === 'rejectionhandled');
        return {mode: denied ? 'denied' : 'available', passed: !!settled(state) && matches && !otherErrors, ...state};
    };
}
