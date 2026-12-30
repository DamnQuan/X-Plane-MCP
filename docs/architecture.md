# 架构

```
LLM ──MCP(stdio JSON-RPC)──► mcp-server (Python)
                                │ 校验/钳制高层意图, 不产生逐帧坐标
                                │ UDP JSON (protocol v1)
                                ▼
                             插件 net 线程 (收/发 UDP, 队列)
                                │ 有界线程安全队列
                                ▼
                             主线程 FlightLoop
                                │ 消费命令 → DataRef 读写 → 相机运动
                                ▼
                       XPLMCamera / XPLMProbe / DataRefs
                                ▼
        OBS ◄──WebSocket v5── mcp-server (录制开始/停止/分镜章节)
```

## 层与职责

| 层 | 目录 | 职责 |
|----|------|------|
| MCP Server | `mcp-server/` | MCP 工具面、参数校验与钳制、UDP 请求/响应匹配（id + 超时重试）、OBS WebSocket 客户端 |
| 协议 | `protocol/` | 信封、方法、错误码、数值边界（`protocol.json` 为唯一真源，代码与其做一致性测试） |
| 插件 | `plugin/` | 主线程 FlightLoop 消费命令、DataRef 封装、XPLMCamera 接管与运镜、AGL 钳制；后台线程只做 UDP 收发 |

## 线程模型（插件）

- **net 线程**：bind UDP 端口，100 ms `SO_RCVTIMEO` 轮询；入站原始报文 → `inbound` 队列；`outbound` 队列 → `sendto`。**不调用任何 `XPLM*`**。
- **主线程（FlightLoop, 每帧）**：`BoundedQueue::drain` 非阻塞取走入站报文 → 解析信封 → 分发方法 → 推进运镜 → 应用位姿与 AGL 钳制 → 响应入 `outbound`。
- 队列满丢弃新项（UDP 语义：丢失可容忍，阻塞不可容忍）。

## 运镜数学

- 关键帧：位置 uniform Catmull-Rom（端点钳位零切线）；yaw/pitch/roll 逐通道 180° 展开后再样条，避免绕远路；`easing=smooth` 对段内参数 u 施加 smoothstep。
- 环绕：方位角自北顺时针；相机位置 = 中心 + 半径·方位/仰角向量 + 高度偏移，姿态由 look-at 反算。
- AGL 钳制：`XPLMProbeTerrainXYZ` 取地形 Y，限位相机 y ≥ 地形 + `min_agl_m`；探测按位移 5 m / 0.5 s 节流。
- 运动结束（或 `camera.stop`）：`XPLMDontControlCamera` 释放控制权；`hold_last=true` 例外，停在末帧。

## 配置

- 插件：`<X-Plane>/Resources/plugins/X-Plane-MCP/xpmcp.ini`（`port`, `min_agl_m`）。
- MCP Server 环境变量：`XPMCP_PLUGIN_HOST/PORT/TIMEOUT/RETRIES`、`OBS_HOST/PORT/PASSWORD`。

## 已知边界

- X-Plane 12 SDK（XPLM400）移除了旧天气模式接口，新天气 API 处于实验期，故协议 v1 不含天气控制（见 `protocol/PROTOCOL.md`）。
- UDP 仅适合同机/局域网；无鉴权，端口绑定 `0.0.0.0` 但建议配合防火墙仅放行本地。
- OBS 章节标记依赖 obs-websocket ≥ 30.2 的 `CreateRecordChapter`。
