# X-Plane-MCP

通过 MCP 协议控制 X-Plane 完成飞行辅助/场景配合、平滑运镜与拍摄录制联动的开源工具链。

- **原生 X-Plane 插件（C++17, 官方 SDK）**：主线程 FlightLoop 消费命令队列、读写 DataRef、通过 `XPLMCamera` 接管并执行 Catmull-Rom 关键帧/环绕运镜、地形探测 AGL 钳制、相机控制权释放；后台线程仅收发本地 UDP。
- **本地 RPC 协议（protocol v1）**：UDP + JSON 信封，带版本号、请求 ID、错误码；定义见 [protocol/PROTOCOL.md](protocol/PROTOCOL.md)，边界真源为 [protocol/protocol.json](protocol/protocol.json)。
- **MCP Server（Python, 零第三方依赖）**：13 个结构化 MCP 工具，高层拍摄意图经校验/钳制后转发，LLM 不推逐帧坐标。
- **OBS 联动**：obs-websocket v5 客户端（纯标准库实现）提供录制开始/停止/分镜章节标记。

```
LLM ──MCP──► mcp-server ──UDP──► X-Plane 插件 (net 线程 → 队列 → FlightLoop → XPLMCamera)
                    └──WebSocket──► OBS (录制)
```

## 目录

```
plugin/      C++ 插件 (含 SDK 无关核心与单元测试)
mcp-server/  Python MCP server (unittest 套件)
protocol/    协议 v1: 信封/方法/错误码/边界
scripts/     fake plugin + 端到端冒烟脚本
docs/        架构说明、构建安装排错
SDK/         X-Plane SDK, 不入库 (用户自备, 见下)
```

## 快速开始

```bash
# 1) SDK: 解压 XPSDK 到仓库根 SDK/ (须含 SDK/CHeaders/XPLM/XPLMDefs.h)
# 2) 编译插件
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
# 3) 安装: 复制 build/plugin/win.xpl → <X-Plane>/Resources/plugins/X-Plane-MCP/win.xpl
# 4) MCP server
pip install -e mcp-server
# 5) 无 X-Plane 验证
python scripts/fake_plugin.py --port 51700 &
python scripts/smoke_test.py    # → SMOKE OK
```

完整步骤、`xpmcp.ini` 配置、`Log.txt` 排错表见 [docs/build.md](docs/build.md)；线程模型与运镜数学见 [docs/architecture.md](docs/architecture.md)。

## MCP 工具一览

`xp_status`, `xp_camera_take_control`, `xp_camera_release_control`, `xp_camera_stop`, `xp_camera_orbit`, `xp_camera_keyframe_shot`, `xp_camera_preset`, `xp_env_set_time`, `xp_replay_set_anchor`, `xp_replay_get_anchor`, `xp_shot_mark`, `xp_record_start`, `xp_record_stop`, `xp_record_chapter`

**导演技法预设**（`xp_camera_preset`，基于飞机当前位置/朝向自动生成关键帧）：
`hitchcock_zoom` 希区柯克变焦（《迷魂记》滑动变焦，主体大小恒定、背景透视畸变）、`crash_push_in` 斯科塞斯急推（《好家伙》）、`crane_reveal` 升降机大揭示、`whip_pan` 甩镜转场、`dutch_orbit` 荷兰角倾斜环绕（《第三盏灯》）、`low_chase` 低角度追逐环绕。可调 `duration_sec`、`scale`（距离倍率）、`roll_deg`/`sweep_deg`（预设相关）。

配置（环境变量）：`XPMCP_PLUGIN_HOST/PORT/TIMEOUT/RETRIES`；`OBS_HOST/PORT/PASSWORD`（不配置时录制工具显式报错）。

## 已知边界

- X-Plane 12 SDK 移除旧天气模式接口、新天气 API 为实验期，协议 v1 不含天气控制。
- UDP 无鉴权，仅建议同机/局域网使用。
- OBS 分镜章节需 obs-websocket ≥ 30.2。

## 许可

本项目以 [GNU AGPL-3.0](LICENSE) 发布（`AGPL-3.0-or-later`）。X-Plane SDK 由 Laminar Research 单独授权，不随本项目分发。
