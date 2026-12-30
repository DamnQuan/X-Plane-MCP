# 构建与安装

## 1. 放置 X-Plane C++ SDK

SDK 受 Laminar Research 单独许可，不入库（`.gitignore` 已忽略 `/SDK/`）。

1. 从 https://developer.x-plane.com/code-sample/xpsdk/ 下载 XPSDK。
2. 解压到仓库根的 `SDK/`，使其满足：

```
SDK/CHeaders/XPLM/XPLMDefs.h
SDK/Libraries/Win/XPLM_64.lib
SDK/Libraries/Lin/XPLM_64.so
SDK/Libraries/Mac/XPLM.framework
```

或使用任意位置：`cmake -DXP_SDK_DIR=<path>`。

## 2. 编译插件（CMake ≥ 3.15, C++17）

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

- Windows：MSVC 或 MinGW-w64（MinGW 需链接 `ws2_32`，CMake 已处理）。产物 `build/plugin/win.xpl`。
- Linux：`build/plugin/lin.xpl`。macOS：`build/plugin/mac.xpl`。
- 逻辑单元测试（不依赖 SDK，与插件一起构建）：`ctest --test-dir build`；或手动运行 `build/plugin/test_json`、`build/plugin/test_vecmath`。

## 3. 安装

复制到 X-Plane：

```
<X-Plane>/Resources/plugins/X-Plane-MCP/win.xpl      (Windows)
<X-Plane>/Resources/plugins/X-Plane-MCP/lin.xpl      (Linux)
<X-Plane>/Resources/plugins/X-Plane-MCP/mac.xpl      (macOS)
```

可选配置 `<X-Plane>/Resources/plugins/X-Plane-MCP/xpmcp.ini`：

```ini
port=51700
min_agl_m=3.0
```

## 4. 安装 MCP Server

Python ≥ 3.10，无第三方依赖：

```bash
pip install -e mcp-server          # 提供命令 xp-mcp-server；无第三方依赖
```

MCP 客户端（如 ZCode/Claude）注册示例：

```json
{
  "command": "python",
  "args": ["-m", "xp_mcp_server"],
  "env": {
    "XPMCP_PLUGIN_HOST": "127.0.0.1",
    "XPMCP_PLUGIN_PORT": "51700",
    "OBS_HOST": "127.0.0.1",
    "OBS_PORT": "4455",
    "OBS_PASSWORD": ""
  }
}
```

（`args` 需含 `mcp-server` 所在路径或先安装；`OBS_*` 不配置时录制工具返回显式错误。）

## 5. 验证（不启动 X-Plane）

```bash
python scripts/fake_plugin.py --port 51700    # 终端 A
python scripts/smoke_test.py                  # 终端 B → SMOKE OK
```

## 6. 排错（X-Plane `Log.txt`）

`Log.txt` 位于 X-Plane 根目录。本插件所有输出带前缀 `[X-Plane-MCP]`：

| 现象 | 检查点 |
|------|--------|
| 无 `[X-Plane-MCP]` 行 | 插件未加载：目录名/文件名（`win.xpl`）是否正确；是否缺少 VC++ 运行库（Windows MSVC 构建） |
| `network start failed (port …): bind() failed` | 端口被占用：换 `xpmcp.ini` 中的 `port`，或结束占用进程 |
| `required aircraft datarefs not found` | X-Plane 版本过旧，缺少 `sim/flightmodel/position/*`（ improbable），反馈 issue |
| `dispatcher init: … datarefs_ok=0` | DataRef 缺失，同上 |
| MCP 工具报 `TIMEOUT` | X-Plane 未运行/插件被禁用；`XPMCP_PLUGIN_PORT` 与 ini 不一致；X-Plane 卡在暂停菜单（FlightLoop 停转） |
| 相机不动 | 查看 `xp_status` 的 `camera_control`；另一插件可能持有相机（本插件 `xplm_ControlCameraForever` 会被覆盖） |
| 相机穿地 | `min_agl_m` 提高；探测失败（无地形网格）时钳制自动跳过 |

## 7. 测试

```bash
ctest --test-dir build                  # C++ 逻辑测试
python -m unittest discover -s mcp-server/tests   # MCP Server 测试
python scripts/smoke_test.py            # 端到端（fake plugin）
```
