# 模块化媒体 ABI v1 与定率整数混音器（`media.h`、`audio_mixer.h`）

[English](../../../api/embedded/media-abi.md) | 简体中文

头文件：`include/aster/media.h`、`include/aster/audio_mixer.h` · ABI 版本：`ASTER_MEDIA_ABI_VERSION`（`1`）· CMake 目标：`aster`

Aster 内核负责 Web 控制平面（`<audio>`、`<video>`、原生播放控件、全屏顶层、缓冲指示、实用 Web Audio 子集、`getUserMedia`/`MediaStream`、Web Speech API）、合成器几何与抗锯齿圆角打洞，以及能力协商；平台/卫星适配层**只需注册自己实际提供的独立媒体模块**。

## 1. 编译期方案档位裁剪

通过 CMake 选项控制体积与多轨/多表面上限（`runtime/media_options.cmake`）：

| 选项 | 可选值 | `max_audio_tracks` | `max_video_surfaces` | 说明 |
| --- | --- | ---: | ---: | --- |
| `USE_AUDIO_SOLUTION` | `NONE` / `TINY` *（默认）* / `MID` / `FULL` | `0` / `1` / `4` / `16` | — | `AsterAudioMixer`（`audio_mixer.c`）仅在 `MID` / `FULL` 档位编入，保证 `TINY` 极小 Flash/RAM 占用。 |
| `USE_VIDEO_SOLUTION` | `NONE` / `TINY` *（默认）* / `MID` / `FULL` | — | `0` / `1` / `4` / `8` | `TINY` 支持单路活动视频表面与圆角打洞。 |

运行期可通过 `aster_media_get_build_profile(&profile)` 查询当前生效档位与上限。

## 2. 七大独立 C11 Provider 模块

| 序号 | 模块结构体 | 注册函数 | 职责 |
| :-: | --- | --- | --- |
| 1 | `AsterMediaAudioOut` | `aster_media_register_audio_out` | 原始音频输出轨（`PCM_S16LE`/`S24LE`/`F32LE`/`IMA_ADPCM`），对接 ALSA / TinyALSA / OSS / I2S DMA / CoreAudio。 |
| 2 | `AsterMediaAudioIn` | `aster_media_register_audio_in` | 原始麦克风采集轨（ALSA/TinyALSA 采集、I2S MEMS 麦）。 |
| 3 | `AsterMediaVideoOut` | `aster_media_register_video_out` | 视频底层/叠加层（DRM / RGA / DMA2D / SW），接收 `AsterMediaViewport`、`ASTER_MEDIA_VP_HOLE_PUNCH` 抗锯齿圆角打洞区域与 `AsterMediaVideoFrame`（`ARGB8888`/`XRGB8888`/`RGB565`/`NV12`/`YUV420P`/`MJPEG`/`DMA_BUF`）。 |
| 4 | `AsterMediaDecoder` | `aster_media_register_decoder` / `unregister_decoder` | 多实例按优先级路由解码器（最多 `ASTER_MEDIA_MAX_DECODERS = 16`：WAV/MP3/MJPEG/VPU/FFmpeg），消费零拷贝 `AsterMediaByteSource`。 |
| 5 | `AsterMediaCamera` | `aster_media_register_camera` | 本地摄像头采集（V4L2 / DVP / UVC）。 |
| 6 | `AsterMediaTts` | `aster_media_register_tts` | 语音合成（本地或云端流式 TTS）。 |
| 7 | `AsterMediaAsr` | `aster_media_register_asr` | 语音识别（本地 KWS/ASR 或云端流式 ASR）。 |

## 3. 流式字节源与线程安全事件通道

- **零拷贝 `AsterMediaByteSource`**：内核向解码器提供统一字节流抽象，覆盖挂载本地文件、`XIP` Flash 只读指针（`ASTER_MEDIA_SRC_XIP`）、无锁 `AsterRing` 管道，以及通过 `aster_media_set_stream_opener(owner, fn, ctx)` 注册的宿主网络流（如 HTTP/1.1 Range，支持 `read`、`seek`、`close`、可选 `buffered_end` 与 `abort`）。
- **线程安全媒体事件**：Provider 工作线程向事件槽发送 `AsterMediaEvent`（`LOADED_METADATA`、`CAN_PLAY`、`BUFFERING`、`TIME_UPDATE`、`ENDED`、`ERROR`、`VIDEO_FRAME`、`VOICE_ENDED`、`SPEECH_START` 等），由 Aster 在所属线程安全投递并自动同步 `<audio controls>` / `<video controls>` 原生控件状态。

## 4. 零堆分配定率整数混音器 `AsterAudioMixer`（`audio_mixer.h`）

在 `MID` / `FULL` 档位（`USE_AUDIO_SOLUTION=MID|FULL`）编译，面向 MCU（约 2.5 KiB SRAM）与低延迟 Linux ALSA 混音：

- **硬实时渲染入口**：`aster_audio_mixer_render(mixer, out_pcm, frame_count)` 保证**零 `malloc`、零浮点运算**，可直接在 I2S DMA / ALSA / CoreAudio 音频回调中调用。
- **复音音效 + 流式通道**：同时混合最多 `ASTER_AUDIO_MIXER_MAX_VOICES`（16）路复音音效（支持 `PCM S16LE` 与 4:1 省 Flash 的 4-bit `IMA-ADPCM`、Q15 增益与可选线性重采样）及最多 `ASTER_AUDIO_MIXER_MAX_STREAMS`（4）路经无锁 `AsterRing` 喂入的流式 PCM 通道（如 BGM / TTS）。
- **线程安全控制接口**：`aster_audio_mixer_create/destroy`、`set_master_gain`、`play_clip`/`stop_voice`/`set_voice_gain`/`stop_all_voices`、`attach_stream`/`detach_stream`/`set_stream_gain`/`set_stream_paused`。

## 5. 外部实时流注册表与低延迟音频 HAL

- **外部实时流（`AsterMediaLiveStreamDesc`）**：原生生产者（芯片/云厂商嵌入式 RTC C SDK、RTMP/RTSP/WHEP 拉流端、本地摄像头推流预览或 WebRTC 引擎）可通过 `aster_media_live_stream_register()` / `unregister()` 发布命名流，通过 `aster_media_live_stream_push_video_argb()`、`aster_media_live_stream_notify_frame()`（打洞底层）与 `aster_media_live_stream_push_audio_pcm()` 推送音视频，并在页面侧通过 `MediaStream` 或 `aster-stream://<stream_id>` 绑定到 `<video>` / `<audio>`。即使 `ASTER_RTC_ENABLE=OFF` 也完整可用。
- **全双工 AEC 与原生 C Base64 PCM 加速**：具备硬件或 DSP 回声消除的 `AsterMediaAudioIn` Provider 可声明 `ASTER_AUDIO_IN_CAP_AEC`，使内置 WebRTC 在播音期间保持全双工采集。实时语音应用可直接调用全局 `audioOut.flush()` 与原生 C `media.audioOut.writeB64()` / `media.audioIn.readB64()`（含 16 kHz → 24 kHz 上采样与峰值电平表），避免 JS 逐块转换卡顿。

## 相关文档

- [CMake 裁剪配置（`USE_AUDIO_SOLUTION` / `USE_VIDEO_SOLUTION`）](cmake-profiles.md)
- [嵌入式能力桥接与 `AsterRing` C API](emb-provider.md)
