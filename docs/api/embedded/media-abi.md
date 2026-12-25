# Modular Media ABI v1 & Integer Audio Mixer (`media.h`, `audio_mixer.h`)

English | [简体中文](../../zh-CN/api/embedded/media-abi.md)

Headers: `include/aster/media.h`, `include/aster/audio_mixer.h` · ABI Version: `ASTER_MEDIA_ABI_VERSION` (`1`) · CMake target: `aster`

Aster core owns the Web control plane (`<audio>`, `<video>`, native player controls, fullscreen top-layer, buffering spinner, practical Web Audio subset, `getUserMedia`/`MediaStream`, Web Speech API), compositor geometry and anti-aliased rounded hole-punching, and capability negotiation. Platform/satellite adapters register **only the independent media modules they provide**.

## 1. Compile-Time Solution Tiers

Control binary footprint and multi-track/multi-surface capacity via CMake (`runtime/media_options.cmake`):

| Option | Values | `max_audio_tracks` | `max_video_surfaces` | Notes |
| --- | --- | ---: | ---: | --- |
| `USE_AUDIO_SOLUTION` | `NONE` / `TINY` *(default)* / `MID` / `FULL` | `0` / `1` / `4` / `16` | — | `AsterAudioMixer` (`audio_mixer.c`) is compiled only in `MID` / `FULL` so `TINY` keeps minimal Flash/RAM footprint. |
| `USE_VIDEO_SOLUTION` | `NONE` / `TINY` *(default)* / `MID` / `FULL` | — | `0` / `1` / `4` / `8` | `TINY` supports single active video surface with rounded-corner hole-punching. |

Inspect the active build profile at runtime via `aster_media_get_build_profile(&profile)`.

## 2. Seven Independent C11 Provider Modules

| # | Module Struct | Registration Function | Responsibility |
| :-: | --- | --- | --- |
| 1 | `AsterMediaAudioOut` | `aster_media_register_audio_out` | Raw PCM playback track (`PCM_S16LE`/`S24LE`/`F32LE`/`IMA_ADPCM`) over ALSA, TinyALSA, OSS, I2S DMA, or CoreAudio. |
| 2 | `AsterMediaAudioIn` | `aster_media_register_audio_in` | Raw microphone/capture track (ALSA/TinyALSA capture, I2S MEMS mic). |
| 3 | `AsterMediaVideoOut` | `aster_media_register_video_out` | Video underlay/overlay plane (DRM, RGA, DMA2D, SW) receiving `AsterMediaViewport` + `ASTER_MEDIA_VP_HOLE_PUNCH` rounded AA hole-punch rects & `AsterMediaVideoFrame` (`ARGB8888`, `XRGB8888`, `RGB565`, `NV12`, `YUV420P`, `MJPEG`, `DMA_BUF`). |
| 4 | `AsterMediaDecoder` | `aster_media_register_decoder` / `unregister_decoder` | Multi-instance priority-routed decoders (up to `ASTER_MEDIA_MAX_DECODERS = 16`: WAV/MP3/MJPEG/VPU/FFmpeg) consuming zero-copy `AsterMediaByteSource`. |
| 5 | `AsterMediaCamera` | `aster_media_register_camera` | Local camera capture (V4L2, DVP, UVC). |
| 6 | `AsterMediaTts` | `aster_media_register_tts` | Speech synthesis (local or cloud streaming TTS). |
| 7 | `AsterMediaAsr` | `aster_media_register_asr` | Speech recognition (local KWS/ASR or cloud streaming ASR). |

## 3. Streaming Byte Source & Event Channel

- **Zero-copy `AsterMediaByteSource`**: Passed by Aster core to registered decoders for mounted files, `XIP` Flash pointers (`ASTER_MEDIA_SRC_XIP`), lock-free `AsterRing` pipes, or host-supplied network streams registered via `aster_media_set_stream_opener(owner, fn, ctx)` (supporting `read`, `seek`, `close`, optional `buffered_end`, and `abort`).
- **Thread-safe Media Events**: Provider worker threads emit `AsterMediaEvent` (`LOADED_METADATA`, `CAN_PLAY`, `BUFFERING`, `TIME_UPDATE`, `ENDED`, `ERROR`, `VIDEO_FRAME`, `VOICE_ENDED`, `SPEECH_START`, etc.) into Aster's event sink; Aster delivers them cleanly on the owner thread and updates `<audio controls>` / `<video controls>` UI state automatically.

## 4. Zero-Malloc Integer `AsterAudioMixer` (`audio_mixer.h`)

Compiled in `MID` and `FULL` tiers (`USE_AUDIO_SOLUTION=MID|FULL`) for MCU (~2.5 KiB SRAM) and low-latency Linux ALSA mixing:

- **Hard Real-Time Render Callback**: `aster_audio_mixer_render(mixer, out_pcm, frame_count)` guarantees **0 heap allocations and 0 floating-point math**, suitable directly inside I2S DMA / ALSA / CoreAudio callbacks.
- **Polyphonic SFX + Streaming Channels**: Mixes up to `ASTER_AUDIO_MIXER_MAX_VOICES` (16) clips (`PCM S16LE` and 4-bit `IMA-ADPCM` for 4:1 Flash savings, Q15 gain, optional linear resampling) plus up to `ASTER_AUDIO_MIXER_MAX_STREAMS` (4) streaming PCM channels fed via lock-free `AsterRing` (e.g., BGM / TTS).
- **Thread-Safe Control API**: `aster_audio_mixer_create/destroy`, `set_master_gain`, `play_clip` / `stop_voice` / `set_voice_gain` / `stop_all_voices`, `attach_stream` / `detach_stream` / `set_stream_gain` / `set_stream_paused`.

## 5. External Live Stream Registry & Realtime Audio HAL

- **External Live Streams (`AsterMediaLiveStreamDesc`)**: Native producers (vendor RTC C SDKs, RTMP/RTSP/WHEP receivers, local camera push previews, or WebRTC engines) can publish named streams with `aster_media_live_stream_register()` / `unregister()`, push frames via `aster_media_live_stream_push_video_argb()` or `aster_media_live_stream_notify_frame()` (for hole-punch underlay), push PCM via `aster_media_live_stream_push_audio_pcm()`, and bind them to `<video>`/`<audio>` via `MediaStream` or `aster-stream://<stream_id>`. Available even when `ASTER_RTC_ENABLE=OFF`.
- **Full-Duplex AEC & Realtime Base64 PCM Helpers**: `AsterMediaAudioIn` providers with hardware or DSP acoustic echo cancellation can advertise `ASTER_AUDIO_IN_CAP_AEC` so full-duplex capture remains active during playback. Hosts and JS realtime voice apps can use global `audioOut.flush()` as well as native C `media.audioOut.writeB64()` and `media.audioIn.readB64()` (including 16 kHz → 24 kHz upsampling and peak metering) to avoid per-chunk JS conversion overhead.

## Related Documentation

- [CMake Build Profiles (`USE_AUDIO_SOLUTION` / `USE_VIDEO_SOLUTION`)](cmake-profiles.md)
- [Embedded Bridge & `AsterRing` C API](emb-provider.md)
