# X-Plane-MCP 协议 v1

插件侧 UDP 传输协议与消息格式。MCP Server 是唯一约定客户端；LLM 不直接产生本协议消息。

## 传输

- UDP,默认 `127.0.0.1:51700`。一帧一条完整 JSON(UTF-8),单包上限 65507 字节。
- 插件收到请求后向来源地址回发响应(同一端口)。响应也为一帧 JSON。
- 超时重试由客户端(MCP Server)负责;插件本身无状态重传。

## 信封

请求:

```json
{"v": 1, "id": "a1b2c3", "type": "camera.orbit", "params": {...}}
```

| 字段   | 类型   | 必填 | 说明                                             |
|--------|--------|------|--------------------------------------------------|
| `v`    | int    | 是   | 协议版本,当前为 1。不符返回 `UNSUPPORTED_VERSION` |
| `id`   | string | 是   | 请求 ID,响应原样返回。1..128 字符                |
| `type` | string | 是   | 方法名,见下表                                    |
| `params` | object | 否 | 方法参数,默认 `{}`                               |

响应:

```json
{"v": 1, "id": "a1b2c3", "ok": true, "data": {...}}
{"v": 1, "id": "a1b2c3", "ok": false, "error": {"code": "INVALID_PARAMS", "message": "..."}}
```

无法解析的信封回发 `{"v":1, "id":"", "ok":false, ...}`,`code` 为 `PARSE_ERROR` 或 `UNSUPPORTED_VERSION`。

## 错误码

| code                  | 含义                                 |
|-----------------------|--------------------------------------|
| `PARSE_ERROR`         | JSON 非法或信封字段缺失/类型错误      |
| `UNSUPPORTED_VERSION` | `v` 不是 1                           |
| `UNKNOWN_METHOD`      | `type` 不在方法表内                  |
| `INVALID_PARAMS`      | 参数缺失、类型错误或取值非法          |
| `OUT_OF_RANGE`        | 数值超限(已在响应 `message` 给出边界)|
| `NOT_READY`           | 插件未启用、相机被占用等前置条件不满足|
| `INTERNAL`            | 插件内部错误                         |

## 方法

### status.query

`params: {}`。返回当前快照:

```json
{"data": {"protocol": 1, "plugin": "0.1.0", "enabled": true, "camera_control": "plugin"|"external"|"none",
          "aircraft": {"x": 0, "y": 0, "z": 0, "lat": 0, "lon": 0, "elevation_ft": 0,
                        "pitch_deg": 0, "roll_deg": 0, "heading_deg": 0},
          "agl_m": 0, "sim_time_sec": 0, "weather_mode": "clear"}}
```

`camera_control` 表示当前外部视角由谁控制:`plugin`(本插件正通过 XPLMControlCamera 接管)、`none`。

### camera.take_control

`params: {}`。请求接管外部相机。若已被本插件接管则幂等返回成功。返回 `{"data": {"camera_control": "plugin"}}`。失败(如回放系统占用)返回 `NOT_READY`。

### camera.release_control

`params: {}`。释放相机控制权。幂等。

### camera.orbit

绕机(或绕锚点)环拍。

```json
{"type": "camera.orbit", "params": {
  "duration_sec": 12.0,
  "radius_m": 45.0,
  "elevation_deg": -18.0,
  "height_offset_m": 0.0,
  "azimuth_start_deg": 30.0,
  "azimuth_rate_deg_s": 15.0,
  "center": "aircraft",        // "aircraft"(每帧跟随)| "anchor"(replay 锚点,无锚点则报 NOT_READY)
  "look_at_center": true
}}
```

约束:`duration_sec` 0.5–600;`radius_m` 5–5000;`elevation_deg` −80–80;`azimuth_rate_deg_s` 绝对值 ≤ 90;`center` ∈ {aircraft, anchor}。相机持续朝向中心(若 `look_at_center`),由 `elevation_deg`/`height_offset_m` 控制俯仰与高度。结束后自动释放相机控制权。

### camera.keyframe.play

关键帧样条运镜。相机位置按 Catmull-Rom 样条插值,角度(yaw/pitch/roll)按最短路径样条插值。

```json
{"type": "camera.keyframe.play", "params": {
  "frames": [
    {"t": 0.0, "pos": [-120.0, 8.0, 60.0], "yaw_deg": 45.0, "pitch_deg": -10.0, "roll_deg": 0.0, "zoom": 1.0},
    {"t": 4.0, "pos": [-40.0, 12.0, 20.0], "yaw_deg": 90.0, "pitch_deg": -14.0, "roll_deg": 0.0},
    {"t": 9.5, "pos": [30.0, 10.0, -30.0], "yaw_deg": 135.0, "pitch_deg": -8.0, "roll_deg": 0.0}
  ],
  "easing": "smooth",          // "linear" | "smooth"(smoothstep 逐段缓动)
  "min_agl_m": 3.0,
  "hold_last": false           // 播完是否停在末帧并保持接管
}}
```

约束:2–64 帧;`t` 严格递增,首帧 `t ≥ 0`,总时长 ≤ 600;`pos` 为飞行器局部坐标系 [x, y, z](米,与 DataRef `sim/flightmodel/position/local_x` 同基准,单位米);角度单位度,roll 限 ±60;`zoom` 可选(0.2–5.0,默认 1.0 = 正常视场,随关键帧插值,用于希区柯克变焦等视场变化镜头)。`min_agl_m` 0–100,钳制生效时在状态日志中记录。未启用相机接管时自动先接管。播放结束:`hold_last=false` 时自动释放控制权。

### camera.stop

`params: {}`。终止当前轨道/关键帧运镜并释放控制权。幂等。

### env.set_time

`params: {"time_sec": 3600.0}`。设置当前一日时刻(0 ≤ time_sec < 86400)。

实现细节(行为约束):插件先写 `sim/time/use_system_time=0` 解除现实时间同步,再写 `sim/time/zulu_time_sec`(XP12 的 `local_time_sec` 为只读派生值)。解除同步后本会话不会自动恢复;如需回到现实时间,再次调用 `env.set_time` 传当前时刻,或在模拟器设置中重新开启现实时间。

> 环境天气控制暂不提供:X-Plane 12 SDK(XPLM400)移除了旧的 `XPLMSetWeatherMode` 模式接口,新天气 API 处于实验期;待其稳定后以新方法加入,届时协议版本递增。

### replay.set_anchor

`params: {}`。把当前飞行器位置/朝向/模拟时刻存为锚点。返回锚点内容。供 `camera.orbit(center="anchor")` 与拍摄复盘使用。

### replay.get_anchor

`params: {}`。返回最近一次锚点;从未设置返回 `NOT_READY`。

### shot.mark

`params: {"name": "S01-推轨入场"}`。在插件日志(X-Plane `Log.txt` 经 XPLMDebugString)写入分镜标记行 `XPMCP mark <name> @ <sim_time>`。`name` 1–120 字符。

## 版本策略

- `v` 递增即不兼容变更;MCP Server 按 `status.query` 返回的 `protocol` 字段校验后拒发。
- 方法只增不改语义;参数收紧必须升版本。
