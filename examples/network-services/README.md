<!-- Aster | A S T E R | 2026-11-17
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Network Services

示例先直接读取本地 `config.json`，再 GET、POST、收发 WebSocket、验证主动取消。
Run demo 可重复执行，Cancel 取消当前请求并关闭连接。可用模拟 GPIO 时同时读写设备。

在 Aster 工程根目录：

```sh
cmake -S . -B build-services -DASTER_BUILD_PLAYGROUNDS=OFF \
  -DASTER_BUILD_GRAPHICS=OFF -DNET_ENABLE=ON -DHTTP_ENABLE=ON \
  -DWEBSOCKET_ENABLE=ON -DTLS_ENABLE=ON
cmake --build build-services -j 6
python3 tools/network_demo_server.py
```

另一终端运行，完成后输出 `NETWORK_DEMO_PASS`：

```sh
build-services/runtime/aster_document --app examples/network-services --run-ms 3000
build-services/runtime/aster_device_document --app examples/network-services --run-ms 3000
python3 tools/pack.py examples/network-services /tmp/network.astp
build-services/runtime/aster_document --app /tmp/network.astp --run-ms 3000
ctest --test-dir build-services -R 'aster_network_' --output-on-failure
```

图形宿主同样安装网络。使用已有双后端构建，打开相应网络选项并重新构建
`aster_view_demo`；将示例复制到临时应用目录，并复制该构建 `runtime/text-fixtures/app/`
中的三份 Noto 字体和许可证，然后用 `--app` 指向它、`--backend cairo|thorvg` 选择后端。
窗口加 `--mock-devices` 可同时安装模拟 GPIO、UART、BLE 和 WLAN；默认不注册模拟器。
当前图形字体集成使用 `--budget-mib 16` 验证，完整 8 MiB 应用验收尚未通过。

`python3 tests/services_view.py VIEW_DEMO FONT_DIRECTORY` 自动建立本地测试 CA 和服务器，
验证两个后端、目录/包、HTTP/HTTPS、WS/WSS、GPIO、取消及未配置信任证书时的拒绝。

改 `config.json` 的 endpoint 可连接其他服务；autoRun=false 时只由按钮触发。
HTTPS／WSS 使用服务器 `--cert certificate.pem --key key.pem`，应用端 endpoint 改为
https，并向宿主传 `--ca ca.pem`。证书须匹配主机名／IP，不关闭证书校验。
测试服务仅监听 127.0.0.1，不用于部署；不依赖额外 Python 包。

支持范围、缓冲上限与错误语义见 [Network & Storage API](../../docs/api/web/network-storage.md)（[中文](../../docs/zh-CN/api/web/network-storage.md)）。
