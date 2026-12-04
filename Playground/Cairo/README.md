<!--
    Aster | A S T E R
    Playground/Cairo/README.md | 2026-11-15
    @link: https://shezw.com
    @author: shezw
    @email: hello@shezw.com
-->

# Cairo play

复现 ThorVG play 的 12 个绘图场景，并用相同协议测量 CPU 绘制时间与绘图堆。
这是 **Cairo 1.18.6 + Pixman 0.46.4** 的精简配置；模糊由单独的 Aster 软件滤镜补齐。

场景内容与行为对应，抗锯齿、渐变插值、位图采样与颜色取整由各自渲染器决定，**不承诺跨引擎逐像素相等**。
每个引擎自身的 native / profiled 构建则要求逐像素一致。

使用 `--headless --single-frame` 时，每进程仅绘制一次，零预热；
使用 `--headless --fixed-frame --warmup 0 --frames 99` 时，同输入连续绘制 100 次（含首次），不修改颜色、几何或位图。
更多关于双图形后端与统一场景接口的说明见 [Scene & Backends API](../../docs/api/graphics/scene-backends.md)（[中文](../../docs/zh-CN/api/graphics/scene-backends.md)）。

## 构建与运行

在 Aster 根目录操作。需要 C/C++ 编译器、CMake 3.20+、Python 3.10+（含 venv/pip）、curl、SDL2 开发包。
macOS 使用现有 Homebrew SDL2；Linux 可使用发行版的 SDL2 development package。
首次配置在 `build/cairo-tools/` 安装锁定的 Meson/Ninja，在 `build/deps/cairo/` 下载和编译源码；不安装系统 Cairo，不修改全局 Python。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 8
ctest --test-dir build --output-on-failure

./build/Playground/Cairo/cairo_play_native --scene curves_morph
./build/Playground/ThorVG/thorvg_play_native --scene curves_morph
```

窗口持续运行，Esc 或关闭窗口退出。采样期间应先关闭交互预览，以免占用 CPU。
`--list` 列出所有场景；CLI 与 ThorVG play 一致：

```sh
./build/Playground/Cairo/cairo_play_native --headless --scene alpha_groups \
  --width 800 --height 480 --warmup 12 --frames 120 \
  --json build/cairo-groups.json --image build/cairo-groups.ppm
```

仅构建原 ThorVG play 时，配置 `-DASTER_PLAY_CAIRO=OFF`。
macOS 默认构建已实跑；Linux ARM64 无窗口构建与单 CPU 实测已通过，Linux SDL 窗口尚未验证。
`-DASTER_HEADLESS_ONLY=ON` 去掉 SDL；`-DASTER_DISABLE_AUTOVECTOR=ON` 同时约束 Cairo、Pixman 和适配层；
Linux 中可用 `--require-single-cpu` 严格检查线程数和 CPU 亲和性。

## 固定配置与裁剪

| 部分 | 配置 |
|---|---|
| Cairo | 1.18.6，官方发布提交 `018b3424a10ecd37450360f21454ecf0f3007e17` |
| Pixman | 0.46.4，官方 tar.xz，校验 SHA512 并锁定 SHA256 |
| 渲染 | Cairo image / ARGB32 + Pixman C 路径，完整重绘，单渲染线程 |
| 优化 | Release / -O3；关闭显式 SIMD，保留编译器自动矢量化 |
| 关闭 | 外部字体后端、PNG、SVG/PDF/PS/脚本输出、Quartz/X11/XCB、GLib、测试/演示依赖 |
| 保留 | 上游核心 image、recording、observer、mime、user-font 等无独立关闭选项的代码；最终 dead-strip |
| 并发 | `CAIRO_NO_MUTEX=1`；Pixman 编译器 TLS 开启；不能并发调用这份 Cairo 构建 |
| 插桩 | 只给两库的 profiled 编译单元强制包含 allocator_redirect.h，不修改渲染算法 |

官方 Cairo 发布站下载过慢，本轮通过 GitHub 镜像取得**官方公告所列同一提交**。
归档 URL、SHA256、Meson 参数写入 `metadata.json` 的 provenance。
上游源码与 license 留在 `build/deps/cairo/`；仓库不复制第三方源码。
若分发可执行文件，需要随分发物保留 Cairo 的 LGPL/MPL 与 Pixman 的 MIT 许可材料。

## 场景对应

| 场景 | Cairo 实现 |
|---|---|
| empty | 包装应用输出像素的 image surface + context |
| rects | 256 个不透明矩形 |
| curves_static / recolor / morph | 96 条路径，每条 12 段三次贝塞尔；同样的填充、1.25px 描边；保存并复用 path 数组 |
| gradients | 128 个圆角矩形，各自持有同参数三色标线性渐变 |
| bitmap_transform | 12 个变换共享借用的 256×256 位图；双线性 + PAD |
| bitmap_update | 修改同一应用像素缓冲，flush / mark_dirty 后重绘 |
| clip | 同 64 个圆形，圆形 path clip |
| alpha_mask | 同 64 个圆形，先整体分组，再用水平渐变 alpha mask 合成 |
| alpha_groups | 同 4 层嵌套组，每层 3 个圆，组整体 opacity=180/255 |
| blur | 同 24 个圆 + Aster CPU 滤镜，匹配 ThorVG 这组参数的实际盒式近似核 |

圆与圆角使用相同 `0.552284f` 贝塞尔系数。曲线控制点沿用 ThorVG play 的 float 公式；Cairo 内部仍会转换为自己的定点表示。
Cairo 使用灰度抗锯齿、默认 tolerance=0.1、miter limit=4；两库没有相同的覆盖率实现。
不使用 recording surface 或整场景栅格结果缓存来替代每帧绘制。

Cairo 的组表面按当前 clip 分配。适配代码给透明组和遮罩提供内容包围盒，包含子组及 1px 保护边。
因此内存对照同时包含库策略和这部分适配策略，不能声称两边执行了相同内部算法。

模糊采用每轴两次半径 5 的盒式滤波，边缘延展、8 位截断。这匹配 ThorVG 1.1.2 `sigma=6, quality=50` 的实际核选择，
不是精确 sigma=6 的高斯卷积。两块矩形工作缓冲按内容包围盒加 halo 分配并复用，全部计入绘图堆。
独立参考测试用直接卷积检查矩形转置、边缘与单像素/单行/单列情况。

## 采样与计量

```sh
python3 Playground/Cairo/tools/sample.py --output Playground/Cairo/reports/local
python3 Playground/ThorVG/tools/sample.py --output Playground/Cairo/reports/local/thorvg-reference
python3 Playground/Cairo/tools/check_window.py --output Playground/Cairo/reports/local/windowed
python3 Playground/Cairo/tools/compare_images.py --output Playground/Cairo/reports/local/comparison
python3 Playground/Cairo/tools/refresh_report.py Playground/Cairo/reports/local
```

每次使用新的输出目录，避免覆盖已有 summary。默认 12 个场景 × 800×480，再加 5 个场景 × 320×240；各 3 次 native 和 3 次 profiled。
每个样本独立进程，1 冷帧 + 12 预热 + 120 稳态帧。`raw/` 保留每帧 render/mutation 时间、阶段快照与哈希。

**时间取 native，内存取 profiled。** 分配器复用 ThorVG play 的 `profile.c`，Cairo 使用只作用于两库编译单元的分配包装，
并额外覆盖 `strdup/strndup`。捕获 Pixman 的 pre-main 构造分配，释放按分配时归属追踪；不替换整个进程的 malloc。

峰值包含 Cairo、Pixman、曲线适配数组及模糊缓冲。SDL、输出目标和原始位图单列；不会用进程 RSS 减基线来猜库内存。
原生输出目标 800×480×4=1,536,000 字节，位图输入 262,144 字节。
PlayScene 栈对象大小单列，栈高水位、系统分配器桶取整、运行库间接分配和代码映射未计入请求堆。

Pixman 的全局调度链在 `main` 前分配并在进程析构时释放；在本机固定为 6,192 字节，计入所有峰值。
`cairo_debug_reset_static_data()` 仅用于所有对象销毁后的采样清理；清理后必须回到这份启动常驻量。
另在同一进程循环 36 次场景生命周期验证无累积增长。

`check_window.py` 对五组场景要求可见窗口与无窗口的完整堆统计、首末帧哈希完全一致。
`compare_images.py` 输出 Cairo 左 / ThorVG 右的并排 PNG，以及 RGB 差异指标；800×480 的 empty、rects 要求跨引擎完全一致。
