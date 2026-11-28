# 上色镀层后处理流水线（COATING）

COATING 是**非减材后处理**流水线：零件几何只按镀层厚度增长（电镀）或完全不动（喷漆、喷墨着色），输出一套喷涂机器人程序，外加可选的逐层区域掩膜图。它与切削磨共用同一套 C ABI 契约，但既不切也不磨。

| 项目 | 取值 |
| --- | --- |
| kind 枚举 / wire 名 | `HSBA_PIPELINE_COATING`（= 10）/ `coating` |
| 阶段逻辑 | `LibHsBaSlicer/Pipeline/coating_pipeline.{hpp,cpp}` → `HsBa::Slicer::Kernel::RunCoating` |
| 程序 / 掩膜写出 | `LibHsBaSlicer/Path/coating_export.{hpp,cpp}` → `SaveCoatingProgram`、`WriteCoatingMasks`、`WriteCoatingChannelMasks` |
| 颜色载体 | `meshmodel/ColoredMesh.{hpp,cpp}` → `ColoredMesh`（**独立类**，只有上色流水线使用，不进 `IModel` 也不进几何池） |
| C ABI 头 | `DllHsBaSlicer/coating_pipeline.h` |
| 配置 / 结果结构体 | `HsBaCoatingPipelineConfig_t` / `HsBaCoatingPipelineResult_t` |
| 产物 | 机器人程序文本 + 掩膜图目录（`<输出名>_masks/layer_0000.png` …）；分区指名颜色时另有每通道子目录与 `channels.json` |

## 一、阶段序列

```mermaid
graph LR
    Load["LoadModel<br/>载入零件"] --> Zone["Zone<br/>按高度分区"]
    Zone --> Slice["Slicing<br/>按喷距分层"]
    Slice --> Spray["Spray<br/>随形螺旋枪路"]
    Spray --> Export["Export<br/>机器人程序 + 掩膜图"]
```

| 阶段 | 进度 | 上报文本 | 说明 |
| --- | --- | --- | --- |
| LoadModel | 0 → 6 | `Loading model...` / `Model loaded` | `model_name` 优先，否则按 `model_path` 以内部键 `hsba_coating_part` 载入 |
| Zone | 10 → 14 | `Partitioning zones...` / `Zones partitioned` | 解析 `zones_json`，得到若干高度带；空表回落为单区 `all`；只有条目指名颜色时才读 `ColoredMesh` 并把颜色解析成墨通道 |
| Slicing | 18 → 30 | `Slicing coating levels...`、逐层回调 `Slicing coating levels`、`Slicing complete` | 层数 `ceil(高度 / spray_pitch)`，层高取每带中点；层间并行 |
| Spray | 32 → 60 | `Generating spray path...` / `Spray path generated` | 每个分区一条连续上升的枪路；一层一圈，圈被重采样为 `samples_per_turn` 个等距点 |
| Export | 70 → 95 | `Exporting robot program...`、`Exporting mask images...`、`Masks exported` | 程序先落盘，掩膜图失败不删除已写程序，但整次运行判失败 |

阶段文本经 `HsBaStageFromText` 分类为 `zone.partition` / `spray.start`，逐层回调落在 `slicing.layer`（详见 [GUI 支撑 API](./gui_support_api.md)）。

## 二、C ABI 入口

```c
HsBaCoatingPipelineConfig_t HsBaCreateDefaultCoatingConfig(void);

HsBaCoatingPipelineResult_t HsBaRunCoatingPipeline(const HsBaCoatingPipelineConfig_t* config,
                                                   HsBaCoatingProgressCallback callback, void* user_data);

void HsBaRunCoatingPipelineAsync(const HsBaCoatingPipelineConfig_t* config,
                                 HsBaCoatingProgressCallback callback, void* user_data,
                                 HsBaCoatingResultCallback result_callback, void* result_user_data);

void HsBaFreeCoatingPipelineResult(HsBaCoatingPipelineResult_t* result);
```

内联初始化器 `HsBaCoatingConfigDefault()` 在 `pipelinetypes/pipeline_types.h` 中，无需链接 DLL；作业化调用为 `HsBaSubmitJob(HSBA_PIPELINE_COATING, ...)`。

`HsBaFreeCoatingPipelineResult`（它同时释放 `output_path`、`error_message` 和 `mask_dir`）只用于 `HsBaRunCoatingPipeline` 的返回值。异步回调拿到的是一份借用快照，回调返回后由作业自身释放，在回调里再调一次会造成二次释放；回调只需要读取字段。

## 三、配置字段

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `model_name` | NULL | 零件模型池名，优先于 `model_path` |
| `model_path` | NULL | 零件模型文件；REST multipart 的上传落点即此字段 |
| `mode` | `HSBA_COAT_PAINT` | PAINT（喷漆）/ PLATING（镀层，轮廓按厚度增长）/ INKJET_MASK（喷墨，强制出掩膜图） |
| `coat_thickness` | 0.02 | 名义镀层厚度 (mm)，也是分区未给 `offset` 时的回退值 |
| `zones_json` | NULL | 区域表 JSON 数组，NULL / 空数组 = 覆盖全高的单区 |
| `color_source_path` | NULL | 颜色源文件，只接受 **.obj（同目录需有 .mtl）**、**.ply（带面 / 顶点色）**，以及装了可选依赖 `cgltf` 时的 **.glb/.gltf（材质色或 COLOR_0 顶点色）**；留空时回落到 `model_path`。没有任何区域指名颜色时该字段不被读取 |
| `spray_pitch` | 4.0 | 相邻枪路的高度间距 (mm)，同时充当涂层分层的层厚；≤0 时按 4.0 处理 |
| `spray_standoff` | 20.0 | 喷嘴离已镀表面的距离 (mm)，直接加到枪路偏置上；≤0 时贴边喷涂 |
| `spray_axis` | `HSBA_MACHINE_AXIS_Z` | 枪体接近轴 Z / X / Y，与切削磨共用 `HsBaMachineAxis_t` |
| `samples_per_turn` | 64 | 每圈重采样点数，下限 3 |
| `robot_brand` | NULL | 控制器语言：`ABB` / `KUKA` / `FANUC`（大小写不敏感），无法识别时回落 ABB |
| `output_path` | NULL | 机器人程序路径；NULL 时取 `<model_name 或 "coating">_coating.txt` |
| `export_mask_images` | 1 | 1 = 在程序旁写出逐层掩膜图；`mode = INKJET_MASK` 时无条件开启 |
| `export_lua_script` | NULL | **Lua 导出脚本文件路径**，须定义 `export_coating()` |
| `capture_geometry` | 0 | 1 = 采集逐层轮廓 / 喷涂区 / 枪路折线 |
| `cancel_flag` | NULL | 指向宿主 `std::atomic<bool>`；NULL = 本次运行不可取消 |

### `zones_json` 的字段

```json
[
  {"name": "base",  "offset": 0.05, "z_from": 0.0,  "z_to": 12.0},
  {"name": "gloss", "offset": 0.02, "z_from": 12.0, "z_to": 60.0, "color": "red"},
  {"name": "trim",  "offset": 0.02, "z_from": 40.0, "z_to": 60.0, "color": [0.1, 0.1, 0.9], "tolerance": 0.2}
]
```

| 键 | 缺省 | 说明 |
| --- | --- | --- |
| `name` | 空 | 仅用于日志与排查，不参与几何 |
| `offset` | `coat_thickness` | 该区独立厚度 (mm)，负值使该条目被跳过 |
| `z_from` | 包围盒底 | 区域下界（沿当前 `spray_axis` 的高度） |
| `z_to` | 包围盒顶 | 区域上界，`z_to <= z_from` 的条目被跳过 |
| `color` | 无 | 该区的墨通道：写颜色源里的**材质名**（不区分大小写），或颜色字面量 `"#rrggbb"` / `"r, g, b"` / `[r, g, b]`（分量 ≤1 按浮点读，否则按 0-255 读）；PLY 源没有材质名，见下文“分色通道掩膜”；不写 = 纯几何区，行为与无颜色时完全一致 |
| `tolerance` | 0.05 | 字面量与调色板条目的单分量最大容许差，只对颜色字面量生效 |

根文档不是数组时立即报错；**单个条目写坏只跳过该条目**，手改表格的一个笔误不会让整个零件涂不上。带 `color` 的条目除外：颜色解析不到就是一个错误，不会静默丢色。

## 四、结果字段

| 字段 | 含义 |
| --- | --- |
| `success` | 1 = 成功；失败与取消均为 0 |
| `total_layers` | 涂层分层数 `ceil(高度 / spray_pitch)`，与是否每层都出枪路无关 |
| `output_path` | 已写出的机器人程序（`malloc` 持有） |
| `error_message` | 失败原因；取消以 `Cancelled: ` 开头 |
| `elapsed_seconds` | 挂钟耗时 |
| `zone_count` | 实际生效的分区数（≥1） |
| `coat_volume` | 镀层体积预算 (mm³)：各层 `(镀后面积 − 零件面积) × spray_pitch` 累加 |
| `mask_dir` | 掩膜图目录；未导出（或导出失败）时为 `NULL` |
| `color_channel_count` | 写到 `mask_dir` 下的分色通道数；0 = 本次运行无颜色（未导出掩膜图时也恒为 0） |
| `geometry_id` | 层几何快照 id，0 = 未采集 |

## 五、枪路几何规则

1. **包络**：零件截面按 `offset` 外偏得涂层轮廓；PLATING 的预览把这条包络线放进 `outlines`，其余模式放零件本身，把已涂区域放进 `fills`。
2. **喷嘴轨迹**：涂层轮廓再外偏 `spray_standoff`，取**面积最大**的那条环作为该层的外廓（内孔不单独走枪）。
3. **连续螺旋**：每圈重采样成 `samples_per_turn` 个等弧长点，且高度在本圈内从该层线性升到下一层——相邻层因此连成一条不间断的螺旋，而不是叠起来的孤立圆环；最顶层保持平走，因为上面已无可升之处。
4. **速度分级**：每段枪路先以 `MoveJ`（`travel_velocity = 100`）接近起点，随后逐点 `MoveL`（`spray_velocity = 30`）喷涂；少于两点的段直接丢弃而不是发一次跳转。
5. **坐标系**：`spray_axis` 非 Z 时，规划在旋转副本 `hsba_coating_work` 上做，枪路在写出前用逆旋转映射回零件坐标系，调用方的模型对象始终不动。

## 六、掩膜图

`export_mask_images = 1` 或 `mode = HSBA_COAT_INKJET_MASK` 时，在输出程序的同级目录建 `<程序名去扩展>_masks`，逐层写 `layer_%04d.png`（编号即层序号，与高度可对齐）。像素取 0.2 mm/格，单边上限 8192 像素，白 = 该区需要上色、黑 = 不上色。某一层的区域为空时跳过该层继续写，只有真正渲染 / 落盘失败才中止，并在 `error_message` 里给出层号与该层 z。

### 分色通道掩膜

有区域指名颜色时，同一个 `_masks` 目录下会**额外**为每个被用到的颜色开一个子目录，目录内仍是同名同规则的 `layer_%04d.png`，并写出一份 `channels.json` 清单：

```
coat_masks/
├─ layer_0000.png …      # 全部区域的总墨区（与无颜色时一致）
├─ ch00-red/layer_0000.png …
├─ ch01-blue/layer_0003.png …
└─ channels.json          # {"channels": [{"name", "dir", "rgb", "levels", "images"}…]}
```

目录名为 `ch<两位序号>-<安全化的通道名>`（只保留字母数字、`_`、`-` 与非 ASCII 字节，截 48 字节；安全化后什么都不剩时退化为 `ch<两位序号>`）。序号按通道首次被用到的顺序，即区域表顺序。

颜色源是 **OBJ** 时通道名就是材质名，`red` 得到 `ch00-red`。**PLY** 没有材质：每个面色自成一个通道，名字取它自己的十六进制写法（`#ff0000`，目录即 `ch00-ff0000`），顺序为文件中首次出现的先后。因此指向 PLY 通道的区域必须在 `color` 里写这个十六进制字面量（或 `r, g, b` 三元组）——颜色**单词**在 PLY 里并不是调色板条目。PLY 颜色源请一律用**三角形而非四边形**：读取器会把多边形面三角化，而颜色表按声明的面数计行，四边形会让三角与颜色错位。

颜色源是 **glTF**（`.glb`，或指向 `.bin` / data-URI 缓冲区的 `.gltf`）时又像 OBJ 一样按材质分色了：通道名是**材质名**，通道颜色是它的 `baseColorFactor`。primitive 没有材质但带 `COLOR_0` 顶点时改用 PLY 那条规则（面色取三个顶点的均值，名字用该色的十六进制写法）。glTF 以 +Y 为上，读取时会旋到切片机的 +Z 空间，所以同一个场景无论导成 `.obj` 还是 `.glb`，颜色都落在相同的高度上。非三角形 primitive（点、线）不参与上墨，直接跳过。这个读取器是可选的：构建里没有 `cgltf` 时，`.glb/.gltf` 会像 `.stl` 一样在格式闸门口被拒。

通道在某层的上墨面积按下面两条判定（slab = `[z − pitch/2, z + pitch/2)`，`pitch` 即 `spray_pitch`）：

1. 该颜色在 slab 内有**水平上色面**→ 取投影覆盖区与该层零件截面、与该区域自身范围的交集；
2. 该颜色在这一层**只有竖直墙**（喷漆时这些面正是被喷到的表面）→ 投影面积为零，整个截面算作该通道；
3. 两者都不成立→ 该层该通道不出图（不占文件编号）。

单头驱动只需继续读根目录的总墨区：`zones_json` 不写 `color` 时，程序文本、根目录图集合与引入颜色前完全一致，`color_channel_count` 为 0。`export_mask_images = 0` 时不开任何通道目录，也不写 `channels.json`。

## 七、Lua 导出入口

`export_lua_script` 是**文件路径**（与 SLA / SLS / LOM 的导出脚本约定一致，区别于 MACHINE 的内联文本）。实际执行方是 `RobotPath::Save(out, script_file, "export_coating")`，因此全局是机器人路径形态：`funcName`（恒为 `"export_coating"`）与 `points`（每项含 `end` / `middle` / `velocity` / `type`，`type` 为 `MoveJ` / `MoveL` / `MoveC`），没有 `startPoint`。执行器只运行 chunk，不会替你调用函数，文件末尾要自己收尾：

```lua
function export_coating()
    local out = {"! PROJECTION= Spraying program"}
    for _, g in ipairs(points) do
        local p = g["end"]
        out[#out + 1] = string.format("%s {%.3f,%.3f,%.3f} V=%.0f", g.type, p.x, p.y, p.z, g.velocity)
    end
    return table.concat(out, "\n")
end

return export_coating()
```

取回文本的优先级是先看 chunk 直接 `return` 的字符串，其次读全局 `result`。涂层侧对空文本不设护栏：脚本忘记调用自身时仍会写出一份空程序（MACHINE 则会报错且不写文件），自检请判断返回文本长度。

导出约定与算子细节见 [流水线 Lua API](../lua_pipeline_api.md)。

## 八、错误信息

| 场景 | `error_message` |
| --- | --- |
| 既无 `model_name` 命中又无 `model_path` | `Pipeline error: COATING needs a part: give model_name (model pool) or model_path (file)` |
| 模型无高度 | `Pipeline error: COATING needs a model with height` |
| `zones_json` 不是数组 | `Pipeline error: zones_json must be a JSON array of zone objects` |
| 所有分区都落在零件横截面之外 | `Pipeline error: no spray pass could be built: the zones cover no cross-section of the part` |
| 区域指名颜色但无任何颜色源路径 | `Pipeline error: COATING zones name a colour but no colour source is set: give color_source_path (or model_path)` |
| 颜色源格式不能携色（如 .stl / .3mf） | `Pipeline error: the colour source must be a .obj with its .mtl library, a coloured .ply or a coloured .glb/.gltf: <路径>`（构建里没有 cgltf 时，文案同时不再提 `.glb/.gltf`，与实际可接受的格式一致） |
| 颜色源读不出 / 本身无颜色 | `Pipeline error: failed to read the colour source: <路径>` / `…: the colour source carries no colours: <路径>` |
| 区域要的颜色颜色源里没有 | `Pipeline error: zone "<区名>" asks for colour "<颜色>" which the colour source does not contain` |
| 通道掩膜写盘失败 | `Pipeline error: failed to write the colour channel masks: <细节>` |
| 机器人程序写盘失败 | `Pipeline error: failed to write the spray program: <细节>` |
| 掩膜图写盘失败 | `Pipeline error: failed to write the zone masks: <细节>`（程序已在盘上，`output_path` 仍有效） |
| 取消标志置位 | `Cancelled: pipeline cancelled` |

## 九、REST 与 Web 控制台

`POST /api/jobs/coating` 提交（`multipart/form-data` 的上传文件写入 `model_path`）；上色作业可再多带一个名为 `color` 的部件，落盘后写入 `color_source_path`（同一作业、同一上传目录，随作业一起回收）；其他工序带 `color` 会被 400 拒绝。`GET /api/pipelines/coating/default-config` 返回字段表与默认值。机器人程序按文本下载，Web 控制台按 `coating` 补 `.txt` 保存名；掩膜图目录（含分色通道子目录）位于作业输出目录下，需按 `mask_dir` 自行取用（REST 不打包）。Web 控制台在工序为 `coating` 时启用可选的颜色文件输入。`?geometry=1` 后 `/api/jobs/{id}/geometry/path` 可读到枪路折线。

## 十、测试与示例

```
tests/GuiApi/coating_pipeline_test.cpp -> gui_coating_pipeline_test
    default_config_carries_the_documented_budget / a_run_without_any_input_reports_why
    paint_mode_writes_a_program_and_one_mask_per_level / masks_are_opt_out
    robot_brand_selects_the_language / plating_mode_budgets_more_for_a_thicker_coat
    zone_table_entries_are_filtered_or_rejected / export_script_overrides_the_program_text
    cancel_flag_stops_the_run_before_it_writes / a_side_axis_still_coats_the_whole_part
    repeated_runs_write_the_same_package / coloured_zones_write_a_mask_stack_per_channel
    a_colour_the_source_lacks_is_reported / a_colour_zone_needs_a_colour_carrying_source
    colour_source_path_overrides_the_model_path / a_glb_colour_source_drives_the_same_channels
    colour_without_masks_writes_no_channel_dirs
    async_entry_delivers_a_borrowed_result
gui_coating_pipeline_test_single_thread -> 同一二进制以 HSBA_PIPELINE_THREADS=1 重跑（单线程路径回归）
tests/Models/colored_mesh_test.cpp       -> colored_mesh_test：OBJ+MTL / PLY / glTF 颜色解析、通道查找、覆盖区与变换（没有 cgltf 时 .glb/.gltf 用例自动不参与编译，格式拒收那条转而断言相反行为）
tests/RestApi/config_roundtrip_test.cpp -> zones_json、color_source_path 等字段的 JSON / proto 往返
tests/RestApi/upload_store_test.cpp     -> BindUploadedModel 写入 coating 的 model_path，BindUploadedColorSource 写入 color_source_path
tests/ParamStore/param_store_test.cpp   -> hsba_param_coating 落库读回 14 字段（含长 zones_json 与 color_source_path）
webui/test/server.test.js               -> offers the colour file only to the pipeline that reads one（控制台只对上色流水线放开第二个上传）、attaches a colour file to the coating submission and to no other（假 DOM 真提交的 model + color 两部件；孤立的颜色文件会记日志说明未上传，而不是静默丢弃）
webui/test/e2e.test.js                  -> paints a coating run from an uploaded colour source：splits the ink by channel from a second uploaded file（box.stl + 带色 box.ply -> ch00-ff0000 / ch01-0000ff，每通道每层一张 PNG 加 channels.json）、paints the same bands from an uploaded box.glb（材质 red/blue -> ch00-red / ch01-blue，同时校验落盘字节与测试自制的容器一致）、refuses the same zones when no colour file came along；rejects a colour part for a pipeline kind that declares no colour field（fdm 带颜色部件 -> 400，两个上传随之删除）
samples/Coating/                        -> 喷漆 / 分区 + 镀层 / 喷墨掩膜 / 自定义导出脚本 / 异步五个示例
```

## 集成指南

- **[DllHsBaSlicer 模块总览](./README.md)** —— 全部流水线入口与配置字段
- **[GUI 支撑 API](./gui_support_api.md)** —— 阶段分类表、作业句柄与层几何
- **[切削磨后处理流水线（MACHINE）](./machine_pipeline.md)** —— 需要点云与减材的另一类后处理

---

[English version](../../en/DllHsBaSlicer/coating_pipeline.md)
