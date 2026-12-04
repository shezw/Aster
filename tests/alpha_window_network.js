/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
function installNetworkProbe(endpoint) {
    document.addEventListener('keydown', event => {
        if (event.key !== 'F12') return;
        const socket = new WebSocket(endpoint.replace('https:', 'wss:') + '/echo', 'aster.echo');
        // Keep the handle reachable until the host closes the active application.
        globalThis.alphaTestSocket = socket;
        socket.onopen = async () => {
            try {
                const get = await fetch(endpoint + '/status');
                if (!get.ok || (await get.json()).value !== 42) throw Error('GET response');
                const post = await fetch(endpoint + '/echo', {method: 'POST', body: 'alpha-dashboard'});
                if (!post.ok || (await post.text()) !== 'alpha-dashboard') throw Error('POST response');
                AsterDemo.update();
                requestAnimationFrame(() => requestAnimationFrame(() => {
                    socket.send(String(AsterDemo.snapshot().revision));
                }));
            } catch (error) {
                console.log('ASTER_NETWORK_ERROR=' + String(error));
            }
        };
        socket.onerror = () => console.log('ASTER_NETWORK_ERROR=websocket');
        socket.onmessage = event => {
            if (socket.readyState === WebSocket.OPEN)
                console.log('ASTER_NETWORK_FRAME=' + event.data);
        };
    });
}
