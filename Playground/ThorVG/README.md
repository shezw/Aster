<!--
Aster | A S T E R
Playground/ThorVG/README.md | 2026-11-15
@link: https://shezw.com
@author: shezw
@email: hello@shezw.com
-->

# ThorVG Play

这项实验回答：CPU 绘制下，ThorVG 的代码与动态内存成本是多少，不同路径、位图和合成负载分别花在哪里。
关于 Aster 正式图形接口与双后端的对比见 [Scene & Backends API](../../docs/api/graphics/scene-backends.md)（[中文](../../docs/zh-CN/api/graphics/scene-backends.md)）。

## 配置

- ThorVG **1.1.2**，提交 `b004a778f53a5df61f06be45748761ae42c52dda`，与已核对的 Espressif 组件一致。
- C11 应用，C API，CPU 后端，零内部 worker。
- 禁用上游显式 SIMD、smart-render、文件 I/O、SVG/Lottie、字体及压缩图像加载器、JS 表达式。原始像素加载保持启用。
- `-O3`，编译器自动向量化保持默认；不是模拟 MCU 指令集。
- 原生版使用未修改的上游源码；插桩版只替换 `tvgAllocator.h` 的四个分配包装入口。上游全局 new/delete 和 new[]/delete[] 已走这些入口。

源码下载和插桩逻辑在 `tools/prepare_thorvg.py`，会审计所启用源码中的分配入口。固定版本变化时必须重新检查这项审计，不能直接更新提交号。

## 构建与展示

以下命令在 Aster 根目录执行：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 6

# 持续显示；关闭窗口或 Esc 退出
./build/Playground/ThorVG/thorvg_play_native --scene curves_morph

# 位图更新，显示 20 秒后结束
./build/Playground/ThorVG/thorvg_play_native --scene bitmap_update --view-seconds 20

./build/Playground/ThorVG/thorvg_play_native --list
```

SDL2 仅负责展示已经由 ThorVG CPU 后端绘制好的像素。这里没有使用 ThorVG 的 GL/WebGPU 后端。

## 重复采样

```sh
ctest --test-dir build --output-on-failure

# 每个场景三次独立进程；同时生成 JSON、CSV、PNG 和中文报告
python3 Playground/ThorVG/tools/sample.py \
  --output Playground/ThorVG/reports/my-run

# 显示真实 SDL 窗口，对比同场景无窗口采样的内存与像素
python3 Playground/ThorVG/tools/check_window.py \
  --output Playground/ThorVG/reports/my-run/windowed

# 单场景采样
./build/Playground/ThorVG/thorvg_play_profiled \
  --headless --scene alpha_groups --width 800 --height 480 \
  --frames 120 --warmup 12 --json /tmp/aster-alpha.json
```

已完成报告不会被采样脚本覆盖，下一次使用新输出目录。

单帧比较：`--headless --single-frame` 只执行一次首次绘制，零预热和后续帧；初始化、构建、绘制、销毁、引擎清理分别计时。
`--headless --fixed-frame --warmup 0 --frames 99` 则保留同一输入连续绘制 100 次（含首次），不调用场景修改逻辑。
两库一起采样：`python3 Playground/tools/single_frame.py --output Playground/reports/my-single-frame-run`；
复算表格：`python3 Playground/tools/single_frame_report.py Playground/reports/my-single-frame-run`。

默认有 12 个场景：空引擎、256 矩形、96 条静态曲线、曲线改色、曲线变形、128 渐变、12 张共用源图的变换位图、位图像素更新、路径裁剪、渐变遮罩、4 层透明组、小区域模糊。后五类中的关键项目在 320×240 另做一次对照。

## 测量范围

**引擎动态内存**由插桩分配器记录请求字节，包含几何对象、路径、覆盖率、渐变表、工作池和合成表面。采样开关是线程局部变量，只对调用线程的 ThorVG 调用范围生效，SDL/AppKit 后台线程不会被记账。释放按分配时的归属扣减，即使释放发生在采样范围之外。

**外部像素内存**独立列出：目标缓冲 `width×height×4`；位图场景另有一张 `256×256×4` 的借用输入图像。它们不出现在引擎堆列中，但会占用整机内存。

**绘制耗时**使用原生版的 `canvas_update + draw + sync`；场景属性修改和应用像素写入另记 `mutation_ns`。每帧完整绘制，保留对象及几何缓存，不用跳过渲染抬高结果。SDL 上传、present、事件循环和导出画面均不在绘制计时内。

**进程 RSS**在阶段边界采样，OS 进程峰值另列。它包含系统库、SDL、调用栈、分配器和采样工具等，用作辅助观察，不作为引擎占用。

请求字节不包含 malloc 桶取整、分配器元数据、插桩头、栈高水位、动态 C++ 运行库内部开销；realloc 在 libc 内部的瞬时搬迁也不可见。当前采样器针对零 worker 配置；启用并行渲染之前需要扩展归属传播与计数同步。

## 验证

- 分配器测试：对齐、calloc、扩缩容、溢出失败、跨采样区释放、后台线程排除。
- 全场景检查：原生/插桩首尾像素完全相同、静态画面稳定、动态画面变化、引擎终止后计数归零。
- 可见窗口检查：初始化 SDL 图形底座后，同一场景的引擎统计与无窗口模式完全相同。
- 保存实际绘制缓冲为 PNG 供视觉检查；这些是应用渲染结果，不是桌面截图。

macOS 已实际运行；Linux ARM64 无窗口构建与单 CPU 实测已通过，Linux SDL 窗口尚未验证。
`-DASTER_HEADLESS_ONLY=ON` 完全去掉 SDL 链接；`-DASTER_DISABLE_AUTOVECTOR=ON` 关闭两库及适配层的编译器自动向量化。
`--require-single-cpu` 要求无 SDL、一个线程、一个允许 CPU，否则退出。

## 文件

- `src/main.c`：SDL 展示、采样阶段、逐帧计时和输出。
- `src/scenes.c`：12 个绘图场景。
- `src/profile.c`：线程限定的引擎内存计数。
- `src/host.c`：macOS/Linux 的时间、RSS 和进程 CPU 采样。
- `tools/sample.py` / `tools/report.py`：独立进程采样与报告（输出到被 `.gitignore` 忽略的 `reports/` 目录）。

ThorVG 的 MIT 许可保留在下载目录的 LICENSE；[上游源码](https://github.com/thorvg/thorvg/tree/b004a778f53a5df61f06be45748761ae42c52dda)。
