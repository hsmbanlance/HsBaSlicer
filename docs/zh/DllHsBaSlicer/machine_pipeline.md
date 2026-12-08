# 切削磨后处理流水线（MACHINE）

MACHINE 是**减材后处理**流水线：对已经打印出来的零件做扫描、比对与切削磨，输出 2.5D 刀路程序。它既不生成层图也不挤出材料，因此与七个增材流水线共享 C ABI 契约，但阶段序列完全独立。

| 项目 | 取值 |
| --- | --- |
| kind 枚举 / wire 名 | `HSBA_PIPELINE_MACHINE`（= 9）/ `machine` |
| 阶段逻辑 | `LibHsBaSlicer/Pipeline/machine_pipeline.{hpp,cpp}` → `HsBa::Slicer::Kernel::RunMachine` |
| 刀路写出 | `LibHsBaSlicer/Path/machine_export.{hpp,cpp}` → `SaveMachinePath` |
| C ABI 头 | `DllHsBaSlicer/machine_pipeline.h` |
| 配置 / 结果结构体 | `HsBaMachinePipelineConfig_t` / `HsBaMachinePipelineResult_t` |
| 产物 | 单个文本刀路文件（`.nc` / `.gcode` / `.tap`），无 zip 包 |

## 一、阶段序列

```mermaid
graph LR
    Load["LoadModel<br/>载入目标 CAD"] --> Align["Align<br/>点云质心配准 + 轴向旋转"]
    Align --> Remesh["Remesh<br/>点云重建网格"]
    Remesh --> Stock["Stock<br/>求待磨除带"]
    Stock --> Toolpath["Toolpath<br/>逐层环切 / zigzag"]
    Toolpath --> Write["WriteFile<br/>G-code + Lua 后处理"]
```

| 阶段 | 进度 | 上报文本 | 说明 |
| --- | --- | --- | --- |
| LoadModel | 0 → 5 | `Loading model...` / `Model loaded` | `model_name` 优先命中模型池，否则按 `model_path` 以内部键 `hsba_machine_target` 载入 |
| Align | 8 → 22 | `Aligning scan...` / `Scan aligned` | 先按 `outlier_k` 过滤（写副本 `hsba_machine_scan_f`），再把 CAD 旋到 +Z 并平移到点云质心 |
| Remesh | 14 | `Remeshing scan...` | `PointCloudToMesh` 以 `voxel_size` 重建为 `hsba_machine_stock`；无点云后端时直接报错 |
| Stock | 23 → 24 | `Computing machining stock...` / `Machining stock computed` | 构造切片拓扑，确定层数 `ceil(高度 / layer_height)` |
| Toolpath | 25 → 78 | `Generating tool path...`、逐层回调 `Generating tool path`、`Tool path generated` | 层间并行，每层写自己的槽位，因此单线程与多线程产出逐字节一致 |
| WriteFile | 85 → 100 | `Writing G-code file...` / `Pipeline complete` | 路径映射回零件坐标系后交给 `SaveMachinePath` |

阶段文本经 `HsBaStageFromText` 分类为 `scan.align` / `scan.remesh` / `stock.compute` / `toolpath.start`（详见 [GUI 支撑 API](./gui_support_api.md)）。

## 二、C ABI 入口

```c
HsBaMachinePipelineConfig_t HsBaCreateDefaultMachineConfig(void);

HsBaMachinePipelineResult_t HsBaRunMachinePipeline(const HsBaMachinePipelineConfig_t* config,
                                                   HsBaMachineProgressCallback callback, void* user_data);

void HsBaRunMachinePipelineAsync(const HsBaMachinePipelineConfig_t* config,
                                 HsBaMachineProgressCallback callback, void* user_data,
                                 HsBaMachineResultCallback result_callback, void* result_user_data);

void HsBaFreeMachinePipelineResult(HsBaMachinePipelineResult_t* result);
```

`pipelinetypes/pipeline_types.h` 另提供无 DLL 依赖的内联初始化器 `HsBaMachineConfigDefault()`。三个入口都可经 `HsBaSubmitJob(HSBA_PIPELINE_MACHINE, ...)` 走带句柄、可取消的真异步路径。

`HsBaFreeMachinePipelineResult` 只用于 `HsBaRunMachinePipeline` 的返回值。异步回调拿到的是一份借用快照，回调返回后由作业自身释放，在回调里再调一次会造成二次释放；回调只需要读取字段。

## 三、配置字段

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `model_name` | NULL | 目标（成品）模型池名，优先于 `model_path` |
| `model_path` | NULL | 目标模型文件；REST multipart 的上传落点即此字段 |
| `scan_name` | NULL | 实测点云池名，需已由宿主 `HsBaPublishModel` 发布 |
| `scan_path` | NULL | 实测点云文件（XYZ / VDB / PLY），`scan_name` 未命中时加载 |
| `stock_allowance` | 0.2 | 磨完保留的表面余量 (mm)，0 = 以 CAD 轮廓为终点 |
| `layer_height` | 0.3 | 每层切深 (mm)；磨削为均匀切深，无首层特例 |
| `cutter_diameter` | 6.0 | 刀具 / 磨头直径 (mm)，须为正 |
| `stepover` | 2.0 | 相邻走刀半径间距 (mm)，实现里被夹到 `min(stepover, 刀半径)` 且不小于 0.001 |
| `strategy` | `HSBA_MACHINE_RING` | RING = 轮廓向内环切（`OffsetFill`，圆角连接）；ZIGZAG = 45° 往复（`ZigzagFill`） |
| `axis` | `HSBA_MACHINE_AXIS_Z` | 分层法向 Z / X / Y；非 Z 通过旋转零件副本实现，切片原语只有一个 |
| `voxel_size` | 0.0 | 重建体素边长 (mm)，0 = 由包围盒自动估计 |
| `outlier_k` | 0 | 统计离群剔除的邻居数，0 = 全部保留 |
| `output_path` | NULL | 刀路文件路径；NULL 时取 `<model_name 或 "machine">_machine.nc` |
| `post_process_lua_script` | NULL | **内联 Lua 脚本文本**（非文件路径），注入 M3 / M5 / M6 / G43 等 CAM 字 |
| `capture_geometry` | 0 | 1 = 采集逐层轮廓 / 磨除带 / 刀路中心，见结果 `geometry_id` |
| `cancel_flag` | NULL | 指向宿主 `std::atomic<bool>`；NULL = 本次运行不可取消 |

> `struct_size` / `capture_geometry` / `cancel_flag` 是 ABI 守卫字段，**不注册进反射表**，因此不出现在配置 JSON、proto 消息与参数宽表中。

## 四、结果字段

| 字段 | 含义 |
| --- | --- |
| `success` | 1 = 成功；失败与取消均为 0，靠 `error_message` 前缀区分 |
| `total_layers` | 实际写出的磨削层数；测量结果已在公差内时为 0 |
| `output_path` | 已写出的刀路文件（`malloc` 持有，须 `HsBaFreeMachinePipelineResult` 释放） |
| `error_message` | 失败原因；取消以 `Cancelled: ` 开头 |
| `elapsed_seconds` | 整个运行的挂钟耗时 |
| `scan_point_count` | 离群剔除后参与重建的点数，未给点云时为 0 |
| `removed_volume` | 计划切除体积 (mm³)，按各层磨除带面积 × `layer_height` 累加 |
| `geometry_id` | 层几何快照 id，0 = 未采集 |

## 五、刀路几何规则

1. **磨除带**：先在目标轮廓上按 `stock_allowance` 向外偏置得到"要停下来的面" `keep`，再取 `实测重建截面 − keep`；实测为空或已在公差内时退回 `keep − CAD 截面`，即只磨掉名义余量。
2. **刀具中心**：磨除带再向内偏一个刀半径；带薄到偏不出轮廓时退化为带本身，宁可不切也不越界。
3. **整层铺刀**：把一个层的所有环当成一个集合铺刀，孤岛不单独铺——否则会把磨除带里已经挖空的内区重新填上，程序就会磨进成品表面。
4. **运动顺序**：每层先以 `G0` 在安全高度走位，落到起点后以 `G1` 切削；进刀那一跳用 `plunge_feed`，同层走刀用 `cut_feed`。安全高度取最高层 + `rapid_height`（`max(1.0, 2 × layer_height)`），换层前提刀。
5. **只发运动字**：`G21 / G90 / G17`、`G0`、`G1` 与 `F`；主轴、冷却、换刀属机床语义，由 Lua 后处理注入，`extrusion` 恒为 0。

## 六、Lua 后处理入口

`post_process_lua_script` 是**脚本源码文本**，随 `SaveMachinePath` 交给 `PointsPath::ToString`：

```lua
-- 全局 points：每个元素含 type / p1 / center / velocity / extrusion
-- 全局 startPoint：起刀点；units：单位串
local out = {}
for _, g in ipairs(points) do
    if g.type == "G1" then out[#out + 1] = string.format("G1 X%.3f Y%.3f Z%.3f F%d", g.p1.x, g.p1.y, g.p1.z, g.velocity) end
end
return "M3 S12000\n" .. table.concat(out, "\n") .. "\nM5\n"   -- 或赋值给全局 result
```

脚本既没返回字符串也没写 `result` 时**不写空文件**，运行以 `failed to write the tool path: the post-process Lua script returned no program text ...` 结束。

## 七、平台门控与错误信息

`HSBA_COPL=OFF` 或缺 OpenVDB 的构建里，配置序列化、REST 列举与提交仍然可用；只有真正给了点云才会命中后端缺失：

| 场景 | `error_message` |
| --- | --- |
| 既无 `model_name` 命中又无 `model_path` | `Pipeline error: MACHINE needs a target: give model_name (model pool) or model_path (file)` |
| 给了点云但本构建无点云后端 | `Pipeline error: MACHINE was given a scan but this build has no point cloud backend` |
| 模型无高度或 `layer_height <= 0` | `Pipeline error: MACHINE needs a model with height and a positive layer_height` |
| `cutter_diameter <= 0` | `Pipeline error: MACHINE needs a positive cutter_diameter` |
| 刀路写盘失败 | `Pipeline error: failed to write the tool path: <细节>` |
| 取消标志置位 | `Cancelled: pipeline cancelled` |

## 八、精度契约

所有长度字段是 `float`，与 `IModel` 全线毫米 float 一致。余量、切深按 0.05 mm 量级使用；**库不承诺更高精度**，需要微米级配磨的工序应在机床侧用刀补完成。比较两个 `stock_allowance` 结果时请用浮点容差，而不是逐位相等。

## 九、REST 与 Web 控制台

`POST /api/jobs/machine`（JSON 请求体，或 `multipart/form-data`——上传文件写入 `model_path`）即可提交；`GET /api/pipelines` 会列出 `machine`，`GET /api/pipelines/machine/default-config` 返回反射生成的字段表与默认值。该 kind 的 result 端点走文件分支，Web 控制台按 `machine` 补 `.nc` 保存名；`?geometry=1` 时可用 `/api/jobs/{id}/geometry` 与 `/api/jobs/{id}/geometry/path` 读到磨除带轮廓与刀路中心折线。

## 十、测试与示例

```
tests/GuiApi/machine_pipeline_test.cpp -> gui_machine_pipeline_test
    default_config_carries_the_documented_budget / a_run_without_any_input_reports_why
    plans_the_nominal_band_when_no_scan_is_given / zigzag_strategy_writes_a_different_program
    post_process_script_rewrites_the_program / cancel_flag_stops_the_plan_before_it_writes
    captured_snapshot_describes_every_level / a_deeper_cut_than_the_part_is_rejected
    a_scan_without_a_backend_says_so / repeated_runs_write_the_same_program
    entries_that_cannot_be_served_refuse_by_name
    async_entry_delivers_a_borrowed_result
gui_machine_pipeline_test_single_thread -> 同一二进制以 HSBA_PIPELINE_THREADS=1 重跑（单线程路径回归）
tests/RestApi/config_roundtrip_test.cpp -> 枚举与字段 JSON / proto 双向往返
tests/RestApi/upload_store_test.cpp     -> BindUploadedModel 写入 machine 的 model_path
tests/ParamStore/param_store_test.cpp   -> hsba_param_machine 落库读回 14 字段
samples/Machine/                        -> 基本 / 自定义参数 / 异步 / Lua 注入四个示例
```

## 集成指南

- **[DllHsBaSlicer 模块总览](./README.md)** —— 全部流水线入口与配置字段
- **[GUI 支撑 API](./gui_support_api.md)** —— 阶段分类表、作业句柄与层几何
- **[上色镀层后处理流水线（COATING）](./coating_pipeline.md)** —— 不减材的另一类后处理

---

[English version](../../en/DllHsBaSlicer/machine_pipeline.md)
