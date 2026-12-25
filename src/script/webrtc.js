/* Aster | A S T E R | WebRTC 1.0 JS Control Plane (delegated to AsterRtcEngine) | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((native, helpers) => {
    'use strict';
    const Target = EventTarget;
    const EventClass = Event;
    const Exception = DOMException;
    const MessageEventClass = globalThis.MessageEvent;

    const SIG_STATES = ['stable', 'have-local-offer', 'have-remote-offer', 'have-local-pranswer', 'have-remote-pranswer', 'closed'];
    const GATHER_STATES = ['new', 'gathering', 'complete'];
    const ICE_STATES = ['new', 'checking', 'connected', 'completed', 'failed', 'disconnected', 'closed'];
    const CONN_STATES = ['new', 'connecting', 'connected', 'disconnected', 'failed', 'closed'];
    const SDP_TYPES = ['offer', 'pranswer', 'answer', 'rollback'];

    function normalizeSdp(desc) {
        if (!desc || typeof desc !== 'object') throw new TypeError('RTCSessionDescriptionInit required');
        const type = String(desc.type || '');
        if (!SDP_TYPES.includes(type)) throw new TypeError('Invalid SDP type: ' + type);
        return { type, sdp: desc.sdp != null ? String(desc.sdp) : '' };
    }

    class RTCSessionDescription {
        constructor(init = {}) {
            if (!init || typeof init !== 'object') throw new TypeError('RTCSessionDescriptionInit required');
            this.type = init.type != null ? String(init.type) : '';
            this.sdp = init.sdp != null ? String(init.sdp) : '';
        }
        toJSON() { return { type: this.type, sdp: this.sdp }; }
    }

    class RTCIceCandidate {
        constructor(init = {}) {
            if (init == null || typeof init !== 'object') throw new TypeError('RTCIceCandidateInit required');
            this.candidate = init.candidate != null ? String(init.candidate) : '';
            this.sdpMid = init.sdpMid != null ? String(init.sdpMid) : null;
            this.sdpMLineIndex = init.sdpMLineIndex != null ? Number(init.sdpMLineIndex) : null;
            this.usernameFragment = init.usernameFragment != null ? String(init.usernameFragment) : null;
        }
        toJSON() {
            return {
                candidate: this.candidate,
                sdpMid: this.sdpMid,
                sdpMLineIndex: this.sdpMLineIndex,
                usernameFragment: this.usernameFragment
            };
        }
    }

    class RTCTrackEvent extends EventClass {
        constructor(type, init = {}) {
            super(type, init);
            this.receiver = init.receiver || null;
            this.track = init.track || null;
            this.streams = Array.isArray(init.streams) ? init.streams.slice() : [];
            this.transceiver = init.transceiver || null;
        }
    }

    class RTCPeerConnectionIceEvent extends EventClass {
        constructor(type, init = {}) {
            super(type, init);
            this.candidate = init.candidate || null;
            this.url = init.url || null;
        }
    }

    class RTCDataChannelEvent extends EventClass {
        constructor(type, init = {}) {
            super(type, init);
            this.channel = init.channel || null;
        }
    }

    class RTCStatsReport extends Map {
        constructor(entries) {
            super(entries || []);
        }
    }

    class RTCRtpSender {
        constructor(pc, track, kind, mid) {
            this._pc = pc;
            this._track = track || null;
            this._kind = kind || (track ? track.kind : 'video');
            this._mid = mid || null;
            this._params = { encodings: [{}], codecs: [], headerExtensions: [], rtcp: { cname: '', reducedSize: true } };
        }
        get track() { return this._track; }
        get dtmf() { return null; }
        get transport() { return null; }
        replaceTrack(withTrack) {
            const oldInfo = this._track ? native.trackInfo(this._track) : null;
            const newInfo = withTrack ? native.trackInfo(withTrack) : null;
            if (withTrack && !newInfo) return Promise.reject(new TypeError('MediaStreamTrack required'));
            if (this._pc._handle) {
                native.replaceTrack(
                    this._pc._handle,
                    oldInfo ? oldInfo.id : '',
                    newInfo ? newInfo.id : '',
                    newInfo ? (newInfo.streamId || '') : ''
                );
            }
            this._track = withTrack || null;
            return Promise.resolve();
        }
        getParameters() { return Object.assign({}, this._params); }
        setParameters(params) {
            if (params && typeof params === 'object') this._params = Object.assign({}, this._params, params);
            return Promise.resolve();
        }
        getStats() { return this._pc.getStats(this._track); }
        static getCapabilities(kind) {
            kind = String(kind || '');
            if (kind !== 'audio' && kind !== 'video') return null;
            return native.getCapabilities(kind, true);
        }
    }

    class RTCRtpReceiver {
        constructor(pc, track, kind, mid) {
            this._pc = pc;
            this._track = track || null;
            this._kind = kind || (track ? track.kind : 'video');
            this._mid = mid || null;
        }
        get track() { return this._track; }
        get transport() { return null; }
        getParameters() { return { codecs: [], headerExtensions: [], rtcp: { cname: '', reducedSize: true } }; }
        getStats() { return this._pc.getStats(this._track); }
        static getCapabilities(kind) {
            kind = String(kind || '');
            if (kind !== 'audio' && kind !== 'video') return null;
            return native.getCapabilities(kind, false);
        }
    }

    class RTCRtpTransceiver {
        constructor(pc, mid, sender, receiver, direction) {
            this._pc = pc;
            this._mid = mid || null;
            this._sender = sender;
            this._receiver = receiver;
            this._direction = direction || 'sendrecv';
            this._currentDirection = null;
            this._stopped = false;
        }
        get mid() { return this._mid; }
        get sender() { return this._sender; }
        get receiver() { return this._receiver; }
        get direction() { return this._direction; }
        set direction(dir) {
            dir = String(dir);
            if (!['sendrecv', 'sendonly', 'recvonly', 'inactive', 'stopped'].includes(dir)) {
                throw new TypeError('Invalid transceiver direction: ' + dir);
            }
            this._direction = dir;
            if (this._pc._handle && this._mid) {
                native.setTransceiverDirection(this._pc._handle, this._mid, dir);
            }
        }
        get currentDirection() { return this._currentDirection; }
        get stopped() { return this._stopped; }
        stop() {
            this._stopped = true;
            this._direction = 'stopped';
            this._currentDirection = 'stopped';
            if (this._pc._handle && this._mid) {
                native.setTransceiverDirection(this._pc._handle, this._mid, 'stopped');
            }
        }
        setCodecPreferences(codecs) {
            if (!Array.isArray(codecs)) throw new TypeError('Codec array required');
            this._codecPreferences = codecs.slice();
        }
    }

    class RTCDataChannel extends Target {
        constructor(dcHandle, info) {
            super();
            this._handle = dcHandle;
            this._id = info.id != null ? info.id : null;
            this._dcId = info.dcId;
            this._label = info.label || '';
            this._protocol = info.protocol || '';
            this._ordered = info.ordered !== false;
            this._maxPacketLifeTime = info.maxPacketLifeTime != null ? info.maxPacketLifeTime : null;
            this._maxRetransmits = info.maxRetransmits != null ? info.maxRetransmits : null;
            this._negotiated = !!info.negotiated;
            this._readyState = info.readyState || 'connecting';
            this._binaryType = 'arraybuffer';
            this._bufferedAmountLowThreshold = 0;
        }
        get label() { return this._label; }
        get id() { return this._id; }
        get ordered() { return this._ordered; }
        get protocol() { return this._protocol; }
        get maxPacketLifeTime() { return this._maxPacketLifeTime; }
        get maxRetransmits() { return this._maxRetransmits; }
        get negotiated() { return this._negotiated; }
        get readyState() { return this._readyState; }
        get binaryType() { return this._binaryType; }
        set binaryType(v) {
            v = String(v);
            if (v === 'arraybuffer' || v === 'blob') this._binaryType = v;
        }
        get bufferedAmount() {
            return this._handle ? native.dcBufferedAmount(this._handle) : 0;
        }
        get bufferedAmountLowThreshold() { return this._bufferedAmountLowThreshold; }
        set bufferedAmountLowThreshold(v) { this._bufferedAmountLowThreshold = Math.max(0, Number(v) >>> 0); }
        send(data) {
            if (this._readyState !== 'open') {
                throw new Exception('RTCDataChannel.readyState is not "open"', 'InvalidStateError');
            }
            if (typeof data === 'string') {
                native.dcSend(this._handle, false, data);
                return;
            }
            if (data instanceof ArrayBuffer) {
                native.dcSend(this._handle, true, data);
                return;
            }
            if (ArrayBuffer.isView(data)) {
                const copy = new Uint8Array(data.buffer, data.byteOffset, data.byteLength).slice();
                native.dcSend(this._handle, true, copy.buffer);
                return;
            }
            native.dcSend(this._handle, false, String(data));
        }
        close() {
            if (this._readyState === 'closed' || this._readyState === 'closing') return;
            this._readyState = 'closing';
            if (this._handle) native.dcClose(this._handle);
            this._readyState = 'closed';
        }
    }
    for (const type of ['open', 'message', 'closing', 'close', 'error', 'bufferedamountlow']) {
        helpers.installHandler(RTCDataChannel.prototype, type);
    }

    function dispatchSimple(target, type) {
        target.dispatchEvent(new EventClass(type));
    }

    class RTCPeerConnection extends Target {
        constructor(configuration = {}) {
            super();
            this._config = configuration && typeof configuration === 'object' ? Object.assign({}, configuration) : {};
            this._signalingState = 'stable';
            this._iceGatheringState = 'new';
            this._iceConnectionState = 'new';
            this._connectionState = 'new';
            this._localDesc = null;
            this._remoteDesc = null;
            this._senders = [];
            this._receivers = [];
            this._transceivers = [];
            this._channels = new Map();
            this._remoteStreams = new Map();
            this._pending = new Map();
            this._canTrickleIceCandidates = true;
            this._handle = native.peerCreate(this._config, ev => this._onNativeEvent(ev));
        }
        get signalingState() { return this._signalingState; }
        get iceGatheringState() { return this._iceGatheringState; }
        get iceConnectionState() { return this._iceConnectionState; }
        get connectionState() { return this._connectionState; }
        get localDescription() { return this._localDesc; }
        get currentLocalDescription() { return this._signalingState === 'stable' ? this._localDesc : null; }
        get pendingLocalDescription() { return this._signalingState !== 'stable' ? this._localDesc : null; }
        get remoteDescription() { return this._remoteDesc; }
        get currentRemoteDescription() { return this._signalingState === 'stable' ? this._remoteDesc : null; }
        get pendingRemoteDescription() { return this._signalingState !== 'stable' ? this._remoteDesc : null; }
        get canTrickleIceCandidates() { return this._canTrickleIceCandidates; }
        get sctp() { return this._connectionState === 'connected' ? { maxMessageSize: 262144 } : null; }

        getConfiguration() { return Object.assign({}, this._config); }
        setConfiguration(cfg) {
            if (cfg && typeof cfg === 'object') this._config = Object.assign({}, this._config, cfg);
        }
        getSenders() { return this._senders.slice(); }
        getReceivers() { return this._receivers.slice(); }
        getTransceivers() { return this._transceivers.slice(); }

        _enqueueRequest(reqId, transform) {
            return new Promise((resolve, reject) => {
                this._pending.set(reqId, { resolve, reject, transform });
            });
        }

        createOffer(optionsOrSuccess, failureCb, options) {
            const legacy = typeof optionsOrSuccess === 'function';
            const opts = legacy ? (options || {}) : (optionsOrSuccess || {});
            const reqId = native.createOffer(this._handle, !!opts.iceRestart);
            const p = this._enqueueRequest(reqId, ev => new RTCSessionDescription({
                type: SDP_TYPES[ev.state] || 'offer',
                sdp: ev.str1 || ''
            }));
            if (legacy) {
                p.then(optionsOrSuccess, failureCb || (() => {}));
                return Promise.resolve();
            }
            return p;
        }

        createAnswer(optionsOrSuccess, failureCb) {
            const legacy = typeof optionsOrSuccess === 'function';
            const reqId = native.createAnswer(this._handle);
            const p = this._enqueueRequest(reqId, ev => new RTCSessionDescription({
                type: SDP_TYPES[ev.state] || 'answer',
                sdp: ev.str1 || ''
            }));
            if (legacy) {
                p.then(optionsOrSuccess, failureCb || (() => {}));
                return Promise.resolve();
            }
            return p;
        }

        setLocalDescription(description, successCb, failureCb) {
            if (description == null) {
                return this.createOffer().then(d => this.setLocalDescription(d));
            }
            const desc = normalizeSdp(description);
            const reqId = native.setLocalDescription(this._handle, desc.type, desc.sdp);
            const p = this._enqueueRequest(reqId, () => {
                this._localDesc = new RTCSessionDescription(desc);
                return undefined;
            });
            if (typeof successCb === 'function') {
                p.then(successCb, failureCb || (() => {}));
                return Promise.resolve();
            }
            return p;
        }

        setRemoteDescription(description, successCb, failureCb) {
            const desc = normalizeSdp(description);
            const reqId = native.setRemoteDescription(this._handle, desc.type, desc.sdp);
            const p = this._enqueueRequest(reqId, () => {
                this._remoteDesc = new RTCSessionDescription(desc);
                return undefined;
            });
            if (typeof successCb === 'function') {
                p.then(successCb, failureCb || (() => {}));
                return Promise.resolve();
            }
            return p;
        }

        addIceCandidate(candidate, successCb, failureCb) {
            if (candidate == null || candidate.candidate === '') {
                const p = Promise.resolve();
                if (typeof successCb === 'function') p.then(successCb, failureCb || (() => {}));
                return p;
            }
            const c = candidate instanceof RTCIceCandidate ? candidate : new RTCIceCandidate(candidate);
            const reqId = native.addIceCandidate(
                this._handle,
                c.candidate,
                c.sdpMid != null ? c.sdpMid : '',
                c.sdpMLineIndex != null ? c.sdpMLineIndex : -1,
                c.usernameFragment != null ? c.usernameFragment : ''
            );
            const p = this._enqueueRequest(reqId, () => undefined);
            if (typeof successCb === 'function') {
                p.then(successCb, failureCb || (() => {}));
                return Promise.resolve();
            }
            return p;
        }

        restartIce() {
            if (this._handle) native.restartIce(this._handle);
        }

        addTrack(track, ...streams) {
            const info = native.trackInfo(track);
            if (!info) throw new TypeError('MediaStreamTrack required');
            const streamId = streams.length > 0 && streams[0] && streams[0].id ? String(streams[0].id) : (info.streamId || '');
            const mid = native.addTrack(this._handle, info.id, streamId, info.kind);
            const sender = new RTCRtpSender(this, track, info.kind, mid);
            const receiver = new RTCRtpReceiver(this, null, info.kind, mid);
            const transceiver = new RTCRtpTransceiver(this, mid, sender, receiver, 'sendrecv');
            this._senders.push(sender);
            this._receivers.push(receiver);
            this._transceivers.push(transceiver);
            return sender;
        }

        removeTrack(sender) {
            if (!(sender instanceof RTCRtpSender)) throw new TypeError('RTCRtpSender required');
            const info = sender._track ? native.trackInfo(sender._track) : null;
            if (info && this._handle) native.removeTrack(this._handle, info.id);
            sender._track = null;
        }

        addTransceiver(trackOrKind, init = {}) {
            const isTrack = typeof trackOrKind !== 'string';
            const info = isTrack ? native.trackInfo(trackOrKind) : null;
            if (isTrack && !info) throw new TypeError('MediaStreamTrack or kind string required');
            const kind = isTrack ? info.kind : String(trackOrKind);
            if (kind !== 'audio' && kind !== 'video') throw new TypeError('Invalid media kind: ' + kind);
            const direction = init && init.direction ? String(init.direction) : 'sendrecv';
            const streamId = (init && Array.isArray(init.streams) && init.streams[0] && init.streams[0].id)
                ? String(init.streams[0].id) : (info && info.streamId ? info.streamId : '');
            const mid = native.addTransceiver(this._handle, kind, direction, info ? info.id : '', streamId);
            const sender = new RTCRtpSender(this, isTrack ? trackOrKind : null, kind, mid);
            const receiver = new RTCRtpReceiver(this, null, kind, mid);
            const transceiver = new RTCRtpTransceiver(this, mid, sender, receiver, direction);
            this._senders.push(sender);
            this._receivers.push(receiver);
            this._transceivers.push(transceiver);
            return transceiver;
        }

        createDataChannel(label, init = {}) {
            if (!arguments.length) throw new TypeError('DataChannel label required');
            const opts = init && typeof init === 'object' ? init : {};
            const ordered = opts.ordered !== undefined ? !!opts.ordered : true;
            const protocol = opts.protocol != null ? String(opts.protocol) : '';
            const maxPacketLifeTime = opts.maxPacketLifeTime != null ? Number(opts.maxPacketLifeTime) : -1;
            const maxRetransmits = opts.maxRetransmits != null ? Number(opts.maxRetransmits) : -1;
            const negotiated = !!opts.negotiated;
            const id = opts.id != null ? Number(opts.id) : -1;
            const res = native.dcCreate(this._handle, String(label), protocol, ordered,
                                        maxPacketLifeTime, maxRetransmits, negotiated, id);
            const dc = new RTCDataChannel(res.handle, {
                dcId: res.dcId,
                id: id >= 0 ? id : (res.dcId & 0xFFFF),
                label: String(label),
                protocol,
                ordered,
                maxPacketLifeTime: maxPacketLifeTime >= 0 ? maxPacketLifeTime : null,
                maxRetransmits: maxRetransmits >= 0 ? maxRetransmits : null,
                negotiated,
                readyState: 'connecting'
            });
            this._channels.set(res.dcId, dc);
            return dc;
        }

        getStats(selector) {
            const info = selector ? native.trackInfo(selector) : null;
            const reqId = native.getStats(this._handle, info ? info.id : '');
            return this._enqueueRequest(reqId, ev => {
                const entries = [];
                if (ev.str1) {
                    try {
                        const arr = JSON.parse(ev.str1);
                        if (Array.isArray(arr)) {
                            for (const item of arr) {
                                if (item && item.id != null) entries.push([String(item.id), item]);
                            }
                        }
                    } catch (_) {}
                }
                return new RTCStatsReport(entries);
            });
        }

        close() {
            if (this._signalingState === 'closed') return;
            this._signalingState = 'closed';
            this._iceConnectionState = 'closed';
            this._connectionState = 'closed';
            for (const dc of this._channels.values()) {
                dc._readyState = 'closed';
            }
            if (this._handle) native.peerClose(this._handle);
            for (const [, p] of this._pending) {
                p.reject(new Exception('RTCPeerConnection closed', 'InvalidStateError'));
            }
            this._pending.clear();
        }

        _onNativeEvent(ev) {
            switch (ev.kind) {
            case 1: { /* ASTER_RTC_EVT_ASYNC_RESULT */
                const p = this._pending.get(ev.reqId);
                if (!p) break;
                this._pending.delete(ev.reqId);
                if (ev.status === 0) {
                    try { p.resolve(p.transform(ev)); }
                    catch (err) { p.reject(err); }
                } else {
                    const name = ev.str1 || 'OperationError';
                    const msg = ev.str2 || 'WebRTC operation failed';
                    p.reject(new Exception(msg, name));
                }
                break;
            }
            case 2: { /* ASTER_RTC_EVT_ICE_CANDIDATE */
                const cand = ev.str1 ? new RTCIceCandidate({
                    candidate: ev.str1,
                    sdpMid: ev.str2 || null,
                    sdpMLineIndex: ev.state >= 0 ? ev.state : null,
                    usernameFragment: ev.str3 || null
                }) : null;
                this.dispatchEvent(new RTCPeerConnectionIceEvent('icecandidate', { candidate: cand }));
                break;
            }
            case 3: { /* ASTER_RTC_EVT_ICE_GATHERING_STATE */
                this._iceGatheringState = GATHER_STATES[ev.state] || 'new';
                if (ev.str1 && this._localDesc) {
                    this._localDesc = new RTCSessionDescription({ type: this._localDesc.type, sdp: ev.str1 });
                }
                dispatchSimple(this, 'icegatheringstatechange');
                break;
            }
            case 4: { /* ASTER_RTC_EVT_ICE_CONNECTION_STATE */
                this._iceConnectionState = ICE_STATES[ev.state] || 'new';
                dispatchSimple(this, 'iceconnectionstatechange');
                break;
            }
            case 5: { /* ASTER_RTC_EVT_CONNECTION_STATE */
                this._connectionState = CONN_STATES[ev.state] || 'new';
                dispatchSimple(this, 'connectionstatechange');
                break;
            }
            case 6: { /* ASTER_RTC_EVT_SIGNALING_STATE */
                this._signalingState = SIG_STATES[ev.state] || 'stable';
                dispatchSimple(this, 'signalingstatechange');
                break;
            }
            case 7: { /* ASTER_RTC_EVT_NEGOTIATION_NEEDED */
                dispatchSimple(this, 'negotiationneeded');
                break;
            }
            case 8: { /* ASTER_RTC_EVT_TRACK */
                const trackId = ev.str1 || '';
                const streamId = ev.str2 || trackId;
                const kind = ev.str3 || 'video';
                const mid = ev.str4 || null;
                const track = native.createRemoteTrack(trackId, streamId, kind, 'Remote ' + kind);
                let stream = this._remoteStreams.get(streamId);
                if (!stream) {
                    stream = native.createRemoteStream(streamId);
                    this._remoteStreams.set(streamId, stream);
                }
                native.addTrackToStream(stream, track);
                const receiver = new RTCRtpReceiver(this, track, kind, mid);
                let transceiver = mid ? this._transceivers.find(t => t._mid === mid) : null;
                if (transceiver) {
                    transceiver._receiver = receiver;
                } else {
                    const sender = new RTCRtpSender(this, null, kind, mid);
                    transceiver = new RTCRtpTransceiver(this, mid, sender, receiver, 'recvonly');
                    this._senders.push(sender);
                    this._transceivers.push(transceiver);
                }
                this._receivers.push(receiver);
                this.dispatchEvent(new RTCTrackEvent('track', {
                    track,
                    streams: [stream],
                    receiver,
                    transceiver
                }));
                break;
            }
            case 12: { /* ASTER_RTC_EVT_DATA_CHANNEL */
                const dc = new RTCDataChannel(ev.dcHandle, {
                    dcId: ev.dcId,
                    id: ev.state >= 0 ? ev.state : (ev.dcId & 0xFFFF),
                    label: ev.str1 || '',
                    protocol: ev.str2 || '',
                    ordered: !!ev.flag,
                    readyState: 'open'
                });
                this._channels.set(ev.dcId, dc);
                this.dispatchEvent(new RTCDataChannelEvent('datachannel', { channel: dc }));
                break;
            }
            case 13: { /* ASTER_RTC_EVT_DC_OPEN */
                const dc = this._channels.get(ev.dcId);
                if (dc) {
                    dc._readyState = 'open';
                    dispatchSimple(dc, 'open');
                }
                break;
            }
            case 14: { /* ASTER_RTC_EVT_DC_MESSAGE */
                const dc = this._channels.get(ev.dcId);
                if (dc) {
                    const data = ev.flag ? ev.data : (ev.str1 || '');
                    dc.dispatchEvent(new MessageEventClass('message', { data }));
                }
                break;
            }
            case 15: { /* ASTER_RTC_EVT_DC_CLOSING */
                const dc = this._channels.get(ev.dcId);
                if (dc) {
                    dc._readyState = 'closing';
                    dispatchSimple(dc, 'closing');
                }
                break;
            }
            case 16: { /* ASTER_RTC_EVT_DC_CLOSE */
                const dc = this._channels.get(ev.dcId);
                if (dc) {
                    dc._readyState = 'closed';
                    dispatchSimple(dc, 'close');
                }
                break;
            }
            case 17: { /* ASTER_RTC_EVT_DC_ERROR */
                const dc = this._channels.get(ev.dcId);
                if (dc) {
                    const errEv = new EventClass('error');
                    errEv.error = new Exception(ev.str2 || 'DataChannel error', ev.str1 || 'OperationError');
                    dc.dispatchEvent(errEv);
                }
                break;
            }
            case 18: { /* ASTER_RTC_EVT_DC_BUFFERED_LOW */
                const dc = this._channels.get(ev.dcId);
                if (dc) dispatchSimple(dc, 'bufferedamountlow');
                break;
            }
            default:
                break;
            }
        }
    }
    for (const type of [
        'icecandidate', 'icecandidateerror', 'iceconnectionstatechange',
        'icegatheringstatechange', 'connectionstatechange', 'signalingstatechange',
        'negotiationneeded', 'track', 'datachannel'
    ]) {
        helpers.installHandler(RTCPeerConnection.prototype, type);
    }

    const exportsMap = {
        RTCPeerConnection,
        webkitRTCPeerConnection: RTCPeerConnection,
        RTCSessionDescription,
        RTCIceCandidate,
        RTCDataChannel,
        RTCRtpSender,
        RTCRtpReceiver,
        RTCRtpTransceiver,
        RTCTrackEvent,
        RTCPeerConnectionIceEvent,
        RTCDataChannelEvent,
        RTCStatsReport
    };
    for (const [name, value] of Object.entries(exportsMap)) {
        if (name !== 'webkitRTCPeerConnection') {
            Object.defineProperty(value.prototype, Symbol.toStringTag, { value: name, configurable: true });
        }
        Object.defineProperty(globalThis, name, { value, writable: true, configurable: true });
    }
})
