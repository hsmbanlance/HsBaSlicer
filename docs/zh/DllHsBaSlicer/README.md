# DllHsBaSlicer 模块

DllHsBaSlicer 是 HsBaSlicer 的**上层 C 导出动态库**，将 [LibHsBaSlicer](../LibHsBaSlicer/) 的 C++ 切片核心封装为一组纯 C ABI 接口，供 **Qt / wxWidgets / Unity / Unreal Engine / C# / Java / Python / Swift** 等任意宿主语言跨平台调用。

内部基于 C++20 协程实现流水线调度，同时提供**同步**与**异步**两套调用方式。

## 设计定位

```
宿主应用（Qt / wxWidgets / Unity / UE / Android / iOS ...）
        │  纯 C ABI（extern "C"）
        ▼
DllHsBaSlicer  ← 本模块：C 导出层（dll / so / dylib / 静态库）
        │  仅调用 LibHsBaSlicer 导出函数
        ▼
LibHsBaSlicer  ← C++ 静态库：预处理 / 切片 / 支撑 / 填充 / 路径生成
```

约束：DllHsBaSlicer 只允许调用 LibHsBaSlicer 的导出接口，不直接触碰更底层模块，保证 ABI 边界清晰。

## 构建产物

| 平台 | 产物 | 说明 |
| --- | --- | --- |
| Windows | `DllHsBaSlicer.dll` + `.lib` 导入库 | 输出至 `bin/<CONFIG>/` |
| Linux | `libDllHsBaSlicer.so` | 共享库 |
| macOS | `libDllHsBaSlicer.dylib` | 共享库 |
| Android | `libDllHsBaSlicer.so` | 共享库，经 JNI 调用 |
| iOS | `libDllHsBaSlicer.a` | **静态库**（iOS 禁止加载任意 dylib） |

所有对外头文件统一导出至安装目录的 `include/HsBaSlicer/` 下。

## 头文件

| 头文件 | 内容 |
| --- | --- |
| `dllexport.h` | `HSBA_SLICER_API` 导出宏 |
| `initialize.h` | `initialize()` 全局初始化（必须最先调用） |
| `model_preprocess.h` | 模型预处理接口（加载/变换/查询/布尔运算/抽壳） |
| `fdm_pipeline.h` | FDM 全流程接口 |
| `sla_pipeline.h` | SLA 全流程接口 |
| `sls_pipeline.h` | SLS 全流程接口 |
| `slm_pipeline.h` | SLM 金属粉末床全流程接口 |
| `lom_pipeline.h` | LOM 叠层实体全流程接口 |
| `tdp_pipeline.h` | 3DP 粘结剂喷射全流程接口 |
| `waam_pipeline.h` | WAAM 电弧增材（机器人）全流程接口 |
| `machine_pipeline.h` | 切削磨后处理全流程接口（点云配准 → 余量 → 2.5D 刀路） |
| `coating_pipeline.h` | 上色镀层后处理全流程接口（分区 → 随形枪路 → 机器人程序 / 掩膜图） |
| `file_transfer_pipeline.h` | 文件传输流水线接口（同步/异步） |
| `param_store_pipeline.h` | 工艺参数存储流水线接口（写入/读取） |
| `config_json_pipeline.h` | 反射驱动的 PipelineConfig ↔ JSON 编解码（默认 JSON、编码、解码） |
| `custom_pipeline.h` | 自定义 Lua 流水线接口（同步/异步） |
| `lua_policy.h` | Lua 受限策略接口（宿主侧开关、预设目录豁免、能力查询） |
| `pipeline_convert.h` | Proto 序列化字节 ↔ C 结构体转换 |
| `lua_register.h` | Lua 扩展函数注册接口（2D/3D/File/事件回调） |
| `event_source_register.h` | C++ 事件源注册接口（Zipper 进度 / DB 事件） |
| `progress_stage.h` | 进度阶段分类接口（阶段文本 ↔ 枚举 ↔ 稳定标识符） |
| `geometry_export.h` | 层几何快照查询接口（轮廓/填充/支撑环、螺旋作业的连续工具路径、引用计数与回收） |
| `job_control.h` | 作业句柄接口（真异步提交、取消、轮询、统一结果视图） |
| `version_info.h` | 版本信息（JSON / XML 字符串） |
| `pipelinetypes/pipeline_types.h` | 全部配置/结果结构体、枚举、回调类型与内联默认值初始化器（**无 DLL 依赖**，可独立包含） |

## API 总览

### 初始化

```c
void initialize(void);   // 进程启动后调用一次
```

### 模型预处理

独立的模型管理接口，支持在流水线运行前/外单独操作模型。模型通过不透明句柄（`void*`）引用，内部引用计数管理生命周期。

#### 基本操作

```c
void* HsBaLoadModel(const char* name, const char* file_path);  // 加载模型（IGL: STL/OBJ/PLY/OFF; OCCT: STEP/IGES/VRML/BREP）
void* HsBaGetModel(const char* name);                          // 获取已加载模型
void  HsBaRemoveModel(const char* name);                       // 从池中移除模型
int   HsBaContainsModel(const char* name);                     // 检查模型是否存在
int   HsBaModelCount(void);                                    // 池中模型数量
int   HsBaCleanupModels(void);                                 // 清理无外部引用的模型
```

#### 变换操作

```c
int HsBaTranslateModel(const char* name, float tx, float ty, float tz);       // 平移
int HsBaRotateModel(const char* name, float qx, float qy, float qz, float qw); // 旋转（四元数）
int HsBaScaleModelUniform(const char* name, float scale);                      // 等比缩放
int HsBaScaleModel(const char* name, float sx, float sy, float sz);            // 非等比缩放
```

#### 查询操作

```c
int HsBaGetModelInfo(const char* name, float out_bbox_min[3], float out_bbox_max[3], float* out_volume);
```

#### 三角网格导出

```c
typedef struct HsBaModelTriangles
{
    int          vertex_count;   // 存储的顶点数
    const float* xyz;            // 展平交错坐标，长度 3 * vertex_count，持有 malloc 块
    int          face_count;     // 存储的三角面片数
    const int*   indices;        // 展平 0 基顶点索引，长度 3 * face_count，位于同一块内
} HsBaModelTriangles_t;

int  HsBaGetModelTriangles(const char* name, HsBaModelTriangles_t* out);
void HsBaFreeModelTriangles(HsBaModelTriangles_t* tris);   // NULL 或已释放：无操作
```

两个数组都位于从 `xyz` 开始、由单个 `malloc` 分配的块内，所有权契约与 `HsBaLayerGeometry_t` 相同：切勿单独 `free` 数组；只调用一次 `HsBaFreeModelTriangles`。即使面片区为空，也会返回块内一个有效（共享）地址而非 NULL，因此无网格模型导出成功且两个计数均为 0。网格模型返回其存储的三角面片；BRep 模型（STEP / IGES / BREP、文本 CSG）按需离散化，数量取决于内核的偏差设置。

#### 文本 CSG（OCCT DRAW）

当 OpenCASCADE 携带其 Draw 模块构建时（vcpkg 特性 `text-csg`，它叠加端口的 `opencascade[tcl]`），可用一段*文本* CSG 脚本来定义 B-Rep 模型，而不必依赖文件。每次求值都在独立 worker 进程中运行，可避免 Tcl `exit` 或 worker 原生崩溃终止 DLL 宿主。这只是崩溃隔离，并非 OS 沙箱：脚本仍拥有 worker 的文件系统和进程权限。REST 服务构建仍默认不编入该特性——`HSBA_BUILD_REST_API=ON` 时 `HSBA_ENABLE_TEXT_CSG` 的默认值 `AUTO` 会解为 `OFF`，因为请求体不可信。`HsBaTextCsgAvailable()` 会报告当前的构建状态。

```c
int   HsBaTextCsgAvailable(void);                              // 返回 1 表示 HsBaBuildCsgModel 可用
void* HsBaBuildCsgModel(const char* name, const char* script, const char* shape_name,
                        char* error_out, int error_cap);      // 不透明句柄，失败返回 NULL
```

`script` 是 DRAW Test Harness 文本，一行一条命令：图元（`box`、`wedge`、`pcylinder`、`pcone`、`psphere`、`ptorus`）、变换（`ttranslate`、`trotate`、`tscale` 等）、工具命令（`compound`、`explode`、`checkshape`、`vprops` 等）以及布尔（`bcut`、`bfuse`、`bcommon`、`bsection`、`bop*`）；Tcl 的 `set` / `expr` 用于参数代入。构建出的模型随后可像从文件加载的模型一样被变换、查询和切片。

与仅返回 NULL 的布尔辅助函数不同，`HsBaBuildCsgModel` 总是把一个以 NUL 结尾的 UTF-8 原因写入 `error_out`（成功时为空），因此一次打印即可覆盖两种结果。`error_out` 为 NULL 或 `error_cap = 0` 时跳过写消息。已存在的 `name` 会被报为失败而非静默替换。

#### 跨线程发布

模型池是**线程局部**的，而流水线协程在执行器线程上运行各阶段，因此在调用方线程构建或加载的模型按名字对 `HsBaRun*Pipeline` 不可见，除非先发布。`HsBaPublishModel(name)` 以同一名字持有一份进程级引用；此后查询、变换、三角导出和流水线共享同一个实例。

```c
int HsBaPublishModel(const char* name);     // 存在（本线程或已发布）时返回 1
int HsBaUnpublishModel(const char* name);   // 丢弃了一份已发布副本时返回 1
```

`HsBaRemoveModel` 会同时删除调用方线程池条目与已发布副本。并发发布相互覆盖：最后发布者持有的实例被共享。

#### 高级操作（需要 CGAL/OCCT）

```c
void* HsBaThickSolidModel(const char* source_name, const char* result_name, float thickness);  // 抽壳（需 OCCT BRep 模型）
void* HsBaBooleanUnion(const char* left_name, const char* right_name, const char* result_name);        // 布尔并集
void* HsBaBooleanIntersection(const char* left_name, const char* right_name, const char* result_name); // 布尔交集
void* HsBaBooleanDifference(const char* left_name, const char* right_name, const char* result_name);   // 布尔差集
void* HsBaBooleanXor(const char* left_name, const char* right_name, const char* result_name);          // 布尔异或
```

#### 句柄管理

```c
void HsBaReleaseModelHandle(void* handle);  // 释放句柄引用（模型仍留在池中）
```

> **内核路由策略**：布尔运算优先使用 OCCT（BRep-BRep），若模型为网格则回退到 IGL/CGAL；抽壳仅支持 OCCT BRep 模型。高级操作在编译期由 `USE_CGAL` 宏控制，不可用时返回 NULL。

#### 模型预处理示例

```c
#include "initialize.h"
#include "model_preprocess.h"

int main(void)
{
    initialize();

    // Load mesh model (IGL)
    void* h1 = HsBaLoadModel("part_a", "models/part_a.stl");
    void* h2 = HsBaLoadModel("part_b", "models/part_b.stl");

    // Transform
    HsBaTranslateModel("part_b", 10.0f, 0.0f, 0.0f);

    // Boolean union (IGL/CGAL fallback for mesh)
    void* merged = HsBaBooleanUnion("part_a", "part_b", "merged");

    // Query
    float bmin[3], bmax[3], vol;
    HsBaGetModelInfo("merged", bmin, bmax, &vol);

    // Release handles
    HsBaReleaseModelHandle(h1);
    HsBaReleaseModelHandle(h2);
    HsBaReleaseModelHandle(merged);

    // Cleanup when done
    HsBaCleanupModels();
    return 0;
}
```

### FDM 流水线

预处理 → 切片 → 支撑 → 填充 → 路径生成，输出标准 3D 打印机 G-code（支持 Marlin / RepRap / Klipper 固件格式）。

```c
HsBaFdmPipelineConfig_t HsBaCreateDefaultConfig(void);

HsBaFdmPipelineResult_t HsBaRunFdmPipeline(const HsBaFdmPipelineConfig_t* config,
                                           HsBaProgressCallback callback, void* user_data);

void HsBaRunFdmPipelineAsync(const HsBaFdmPipelineConfig_t* config,
                             HsBaProgressCallback callback, void* user_data,
                             HsBaResultCallback result_callback, void* result_user_data);

void HsBaFreePipelineResult(HsBaFdmPipelineResult_t* result);
```

#### GCode 固件选择

通过 `gcode_firmware` 字段指定目标固件，输出对应规范的 GCode：

| 枚举值 | 固件 | 特性 |
| --- | --- | --- |
| `HSBA_GCODE_MARLIN` | Marlin（默认） | M104/M109 温度等待、G92 E0、M82/M83 |
| `HSBA_GCODE_REPRAP` | RepRap/RRF | 额外 M106 风扇控制 |
| `HSBA_GCODE_KLIPPER` | Klipper | SET_PRESSURE_ADVANCE、M220/M221、SET_FAN_SPEED |

#### 打印机配置字段（新增）

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `gcode_firmware` | `HSBA_GCODE_MARLIN` | 目标固件类型 |
| `nozzle_diameter` | 0.4 | 喷嘴直径 (mm) |
| `filament_diameter` | 1.75 | 耗材直径 (mm) |
| `nozzle_temp` | 200.0 | 喷嘴温度 (°C) |
| `bed_temp` | 60.0 | 热床温度 (°C) |
| `retract_length` | 1.0 | 回抽长度 (mm) |
| `retract_speed` | 40.0 | 回抽速度 (mm/s) |
| `first_layer_speed` | 20.0 | 首层速度 (mm/s) |
| `spiral_mode` | 0 | 外壁螺旋连续化（花瓶模式，0=false, 1=true）；启用后外轮廓输出为单条挤出连续的爬升螺旋线，并跳过逐层填充与支撑 |
| `randomize_start_point` | 0 | 起点随机化（0=false, 1=true）；启用后每层填充中的闭合轮廓/偏置环起点被旋转到边上均匀采样的随机分裂点（按层确定），错开层间与嵌套环的挤出接缝；仅线成型工艺（FDM/TDP/WAAM）可选 |
| `gcode_thumbnails` | 0 | 将模型投影预览图嵌入 G-code 头部注释（0=false, 1=true）；详见[「G-code 预览图注释块」](#g-code-预览图注释块)。只有 FDM 流水线读取该字段 |
| `gcode_thumbnail_size` | 0 | 每张预览图长边的像素数；0 表示默认 256，其余取值被钳制到 [32, 512]；仅在 `gcode_thumbnails` 为 1 时读取 |

#### G-code 预览图注释块

`gcode_thumbnails` 为 1 时，FDM 流水线投影的是**原始模型三角网格**（不是切片后的轮廓，也不是输出的
运动指令），正交投到两个平面：XY 俯视 `model_top` 与 XZ 侧视 `model_side`；每个轮廓光栅化为灰度 PNG
（白前景黑底）后做 Base64 编码，再以注释行的形式写进 G-code，使单个 `.gcode` 文件保持自描述。

所有注释块都写在**文件最前面，位于 `; Generated by HsBaSlicer` 之前**：预览只需要读文件头部，而几 MB
的 G-code 也只有放在头部才读得起：

```
; thumbnail begin name=model_top width=256 height=256 format=png b64len=13142
; iVBORw0KGgoAAAANSUhEUgAA...   （每行 72 个 Base64 字符，行首恰好一个 "; "）
; thumbnail end name=model_top
```

无法产出的那个视图只输出一行而非图片，这让读取方能区分「这张预览被跳过了，原因是……」与「根本没开这个
功能」：

```
; thumbnail skipped name=model_side reason=mesh_too_large
```

`begin` 行的键集为 `name`、`width`、`height`、`format`、`b64len`，其中 `b64len` 是 **Base64 文本的字符数**
（不是解码后的字节数）。`reason` 只能是以下四个之一：`mesh_too_large`（网格超过 200000 三角面的投影
预算）、`empty_silhouette`（投影无面积）、`render_failed`（光栅化失败）、`image_too_large`（编码后的图
超过 48 KiB 预算——该预算保证两个注释块加头部仍落在 64 KiB 的头部读取范围内）。超预算的图片或超面的
网格不会影响另一视图。

> **该注释块格式为本项目自有格式。** 它有意**不**声称为 OctoPrint / PrusaSlicer / Cura 的缩略图语法——
> 那些格式使用 `; thumbnail <宽x高>:<序号>:` 行前缀且键集不同，本项目无可引用的第三方语法规范。需要兼容
> 其中某一种时，应在同一位置额外输出对应行，而不是重新解释这里的格式。`gcode_thumbnails` 为 0（默认）时
> 不输出任何行，头部与早期版本逐字节相同，因此 C 宿主行为不变。

### SLA 流水线

预处理 → 切片 → 地板/筏 → 支撑 → 导出（zip 层图），输出 PNG/JPG/SVG 层图压缩包。

```c
HsBaSlaPipelineConfig_t HsBaCreateDefaultSlaConfig(void);

HsBaSlaPipelineResult_t HsBaRunSlaPipeline(const HsBaSlaPipelineConfig_t* config,
                                           HsBaSlaProgressCallback callback, void* user_data);

void HsBaRunSlaPipelineAsync(const HsBaSlaPipelineConfig_t* config,
                             HsBaSlaProgressCallback callback, void* user_data,
                             HsBaSlaResultCallback result_callback, void* result_user_data);

void HsBaFreeSlaPipelineResult(HsBaSlaPipelineResult_t* result);
```

### SLS 流水线

预处理 → 切片 → Lua 脚本导出（无标准输出格式，完全由导出脚本决定）。

```c
HsBaSlsPipelineConfig_t HsBaCreateDefaultSlsConfig(void);

HsBaSlsPipelineResult_t HsBaRunSlsPipeline(const HsBaSlsPipelineConfig_t* config,
                                           HsBaSlsProgressCallback callback, void* user_data);

void HsBaRunSlsPipelineAsync(const HsBaSlsPipelineConfig_t* config,
                             HsBaSlsProgressCallback callback, void* user_data,
                             HsBaSlsResultCallback result_callback, void* result_user_data);

void HsBaFreeSlsPipelineResult(HsBaSlsPipelineResult_t* result);
```

> SLS 的 `export_lua_script` 字段**不可为 NULL**。

### SLM 流水线

金属粉末床熔融（激光 / 电子束选区熔化）。流程与 SLS 完全一致（预处理 → 切片 → Lua 脚本导出 zip + 数据库登记，无地板/支撑），额外携带金属专属参数（材料、能量源、保护气），随配置一并交给导出脚本。

```c
HsBaSlmPipelineConfig_t HsBaCreateDefaultSlmConfig(void);

HsBaSlmPipelineResult_t HsBaRunSlmPipeline(const HsBaSlmPipelineConfig_t* config,
                                           HsBaSlmProgressCallback callback, void* user_data);

void HsBaRunSlmPipelineAsync(const HsBaSlmPipelineConfig_t* config,
                             HsBaSlmProgressCallback callback, void* user_data,
                             HsBaSlmResultCallback result_callback, void* result_user_data);

void HsBaFreeSlmPipelineResult(HsBaSlmPipelineResult_t* result);
```

#### 配置字段

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `layer_height` / `first_layer_height` | 0.06 / 0.08 | 层高 / 首层高 (mm) |
| `laser_power` | 200.0 | 激光功率 (W) |
| `scan_speed` | 1000.0 | 扫描速度 (mm/s) |
| `hatch_spacing` / `hatch_rotation` | 0.1 / 67.0 | 填充线距 (mm) / 层间旋转角 (°) |
| `bed_temperature` | 100.0 | 粉末床温度 (°C) |
| `material` | `HSBA_SLM_MATERIAL_TITANIUM` | 金属粉末：IRON / ALUMINUM / TITANIUM / UNKNOWN |
| `light_source` | `HSBA_SLM_LIGHT_LASER` | 能量源：LASER / EBEAM / UNKNOWN |
| `protect_gas` | `HSBA_METAL_GAS_ARGON` | 保护气：ARGON / HELIUM / N2 / CO2 / UNKNOWN |
| `export_lua_script` | NULL | 导出 Lua 脚本路径（**不可为 NULL**） |
| `export_lua_func` | NULL | 导出函数名，NULL 时为 `export_slm` |
| `output_path` | NULL | 输出路径 |

### LOM 流水线

叠层实体制造（薄片逐层粘结 + 激光切割）。按片厚逐层切片，把每层轮廓及切割 / 粘结参数交给 Lua 导出脚本。

```c
HsBaLomPipelineConfig_t HsBaCreateDefaultLomConfig(void);

HsBaLomPipelineResult_t HsBaRunLomPipeline(const HsBaLomPipelineConfig_t* config,
                                           HsBaLomProgressCallback callback, void* user_data);

void HsBaRunLomPipelineAsync(const HsBaLomPipelineConfig_t* config,
                             HsBaLomProgressCallback callback, void* user_data,
                             HsBaLomResultCallback result_callback, void* result_user_data);

void HsBaFreeLomPipelineResult(HsBaLomPipelineResult_t* result);
```

#### 配置字段

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `layer_height` / `first_layer_height` | 0.2 / 0.2 | 片厚 / 首片厚 (mm) |
| `cut_speed` / `cut_power` / `cut_margin` | 300.0 / 0.8 / 0.5 | 激光切割速度 (mm/s) / 功率 [0,1] / 轮廓偏移 (mm) |
| `bond_temperature` / `bond_pressure` / `bond_time` | 150.0 / 1.0 / 5.0 | 粘结温度 (°C) / 压力 (MPa) / 每层时间 (s) |
| `seal_contour` | 1 | 零件边缘封边 (0=false, 1=true) |
| `cut_mode` | `HSBA_LOM_CUT_CONTOUR` | 切割模式：CONTOUR（轮廓切割）/ HALFTONE（半调切割） |
| `export_lua_script` | NULL | 导出 Lua 脚本路径（**不可为 NULL**） |
| `export_lua_func` | NULL | 导出函数名，NULL 时为 `export_lom` |
| `output_path` | NULL | 输出路径 |

### 3DP 流水线

粘结剂喷射（粉末床 + 液体粘结剂）。逐层切片，把每层喷头点阵轮廓及喷头 / 固化参数交给 Lua 导出脚本。

```c
HsBaTdpPipelineConfig_t HsBaCreateDefaultTdpConfig(void);

HsBaTdpPipelineResult_t HsBaRunTdpPipeline(const HsBaTdpPipelineConfig_t* config,
                                           HsBaTdpProgressCallback callback, void* user_data);

void HsBaRunTdpPipelineAsync(const HsBaTdpPipelineConfig_t* config,
                             HsBaTdpProgressCallback callback, void* user_data,
                             HsBaTdpResultCallback result_callback, void* result_user_data);

void HsBaFreeTdpPipelineResult(HsBaTdpPipelineResult_t* result);
```

#### 配置字段

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `layer_height` / `first_layer_height` | 0.1 / 0.12 | 层高 / 首层高 (mm) |
| `head_count` | 128 | 打印喷头喷嘴数 |
| `drop_spacing` | 0.05 | 粘结剂墨点间距 (mm) |
| `binder_saturation` | 0.6 | 粘结剂饱和度 [0,1] |
| `ink_curing_time` | 1.0 | 每层固化时间 (s) |
| `bed_temperature` | 40.0 | 粉末床温度 (°C) |
| `binder_mode` | `HSBA_TDP_SINGLE` | 模式：FULL_COLOR（全彩）/ SINGLE（单色）/ SINTERING（烧结） |
| `spiral_mode` | 0 | 外轮廓螺旋连续化 (0=false, 1=true) |
| `randomize_start_point` | 0 | 逐层随机化闭合轮廓起点到边上随机分裂点，错开沉积接缝 (0=false, 1=true)；仅线成型工艺可选 |
| `export_lua_script` | NULL | 导出 Lua 脚本路径（**不可为 NULL**） |
| `export_lua_func` | NULL | 导出函数名，NULL 时为 `export_tdp` |
| `output_path` | NULL | 输出路径 |

### WAAM 流水线

电弧增材制造（机器人逐道金属熔敷）。与粉床工艺根本不同：输出为**机器人语言程序**（ABB / KUKA / FANUC），而非层图压缩包。`UNKNOWN` 机器人型号需提供 Lua 路径脚本自定义代码生成。

```c
HsBaWaamPipelineConfig_t HsBaCreateDefaultWaamConfig(void);

HsBaWaamPipelineResult_t HsBaRunWaamPipeline(const HsBaWaamPipelineConfig_t* config,
                                             HsBaWaamProgressCallback callback, void* user_data);

void HsBaRunWaamPipelineAsync(const HsBaWaamPipelineConfig_t* config,
                              HsBaWaamProgressCallback callback, void* user_data,
                              HsBaWaamResultCallback result_callback, void* result_user_data);

void HsBaFreeWaamPipelineResult(HsBaWaamPipelineResult_t* result);
```

#### 配置字段

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `layer_height` / `first_layer_height` | 0.8 / 1.0 | 道高/层高 / 首层高 (mm) |
| `bead_width` | 1.2 | 熔敷焊道宽度 (mm) |
| `travel_speed` / `wire_feed_speed` | 8.0 / 5.0 | 焊枪行走速度 (mm/s) / 送丝速度 (m/min) |
| `arc_current` / `arc_voltage` | 180.0 / 22.0 | 焊接电流 (A) / 电弧电压 (V) |
| `gas_flow_rate` | 15.0 | 保护气流量 (L/min) |
| `material` | `HSBA_WAAM_MATERIAL_STEEL` | 材料：STEEL / ALUMINUM / TITANIUM / COPPER / UNKNOWN |
| `welding_process` | `HSBA_WAAM_WELD_ARC` | 工艺：ARC（电弧）/ LASER（激光）/ UNKNOWN |
| `protection` / `protect_gas` | `SHIELD_GAS` / `ARGON` | 保护方式（屏蔽气/真空）/ 保护气体 |
| `interpass_temperature` | 100.0 | 道间温度 (°C) |
| `robot_type` | `HSBA_WAAM_ROBOT_ABB` | 机器人：ABB / KUKA / FANUC / UNKNOWN（需 Lua 路径脚本） |
| `path_lua_script` / `path_lua_func` | NULL | 自定义机器人代码生成脚本与函数名（可选，NULL 时内置，默认 `export_waam`） |
| `spiral_mode` | 0 | 外壁单道连续爬升熔敷 (0=false, 1=true) |
| `randomize_start_point` | 0 | 逐层随机化闭合轮廓起点到边上随机分裂点，错开熔敷起始缝 (0=false, 1=true)；仅线成型工艺可选 |
| `output_path` | NULL | 输出机器人程序路径 |

> WAAM 结果结构体的输出字段为 `output_path`（机器人程序路径），而非其余流水线的 `export_path`。

### 文件传输流水线

校验 → 连接池建立 → 逐文件传输，将本地文件发送至远程执行器服务。

```c
HsBaFileTransferPipelineConfig_t HsBaCreateDefaultFileTransferConfig(void);

HsBaFileTransferPipelineResult_t HsBaRunFileTransferPipeline(
    const HsBaFileTransferPipelineConfig_t* config,
    HsBaFileTransferProgressCallback callback, void* user_data);

void HsBaRunFileTransferPipelineAsync(
    const HsBaFileTransferPipelineConfig_t* config,
    HsBaFileTransferProgressCallback callback, void* user_data,
    HsBaFileTransferResultCallback result_callback, void* result_user_data);

void HsBaFreeFileTransferPipelineResult(HsBaFileTransferPipelineResult_t* result);
```

#### 配置字段

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `host` | NULL | 远程主机地址 |
| `port` | NULL | 远程服务端口 |
| `pool_size` | 4 | 连接池大小 [1, 16] |
| `file_paths` | NULL | 待传输文件路径数组 |
| `file_count` | 0 | 文件数量 |

### 工艺参数存储流水线

把各流水线的工艺参数（`HsBa*PipelineConfig_t` 结构体）持久化到数据库以便**复用**：按业务唯一键 upsert 写入（Save）、按键回填读取（Load）。底层复用 fileoperator 的 ParamStore 反射/类型收敛机制，按工艺类型分宽表存储，无需为每种工艺单独建表。同步接口，单次调用内部完成「建连 → 建表 → 执行 → 断开」。

```c
HsBaParamStoreResult_t HsBaSavePipelineParams(const HsBaParamStoreConn_t* conn, HsBaPipelineKind kind,
                                              const char* table, const char* key, const void* config);

HsBaParamStoreResult_t HsBaLoadPipelineParams(const HsBaParamStoreConn_t* conn, HsBaPipelineKind kind,
                                              const char* table, const char* key, void* out_config);

void HsBaFreeLoadedPipelineConfig(HsBaPipelineKind kind, void* config);
void HsBaFreeParamStoreResult(HsBaParamStoreResult_t* result);
```

#### 连接结构 `HsBaParamStoreConn_t`

| 字段 | 说明 |
| --- | --- |
| `backend` | 存储后端：`HSBA_PARAM_BACKEND_SQLITE` / `_MYSQL` / `_POSTGRESQL`（Android/iOS 仅 SQLite） |
| `sqlite_path` | SQLite 数据库文件路径（SQLite 后端使用） |
| `host` / `port` / `user` / `password` / `database` | MySQL/PostgreSQL 连接参数；`port` 传 `0` 表示使用适配器默认端口 |

#### 参数说明

| 参数 | 说明 |
| --- | --- |
| `kind` | 配置类型 `HsBaPipelineKind`（FDM/SLA/SLS/SLM/LOM/TDP/WAAM/CUSTOM/FILETRANSFER/MACHINE/COATING），须与 `config` 指向的结构体一致 |
| `table` | 目标表名；传 `NULL` 或 `""` 时按 `kind` 派生默认表名（如 `hsba_param_fdm`） |
| `key` | 业务唯一键（如模板名），不可为 `NULL` |
| `config` / `out_config` | 指向对应的 `HsBa*PipelineConfig_t` 结构体；读取前建议先用 `HsBa*ConfigDefault()` 初始化 |

#### 结果结构 `HsBaParamStoreResult_t`

| 字段 | 说明 |
| --- | --- |
| `success` | `0`/`1`；读取未命中或后端不可用时为 `0`（不吞错误码） |
| `param_id` | Save 落库行 id；Load 命中回填原 id |
| `error_message` | UTF-8 错误信息，用 `HsBaFreeParamStoreResult` 释放 |
| `elapsed_seconds` | 本次调用耗时（秒） |

> **字符串所有权**：`HsBaLoadPipelineParams` 回填到 `out_config` 内的 `const char*` 字段由库 `malloc` 分配，`NULL` 字段保持 `NULL`；在复用或丢弃该结构体前必须调用 `HsBaFreeLoadedPipelineConfig(kind, &cfg)` 释放。`error_message` 独立由 `HsBaFreeParamStoreResult` 释放。

> **后端可用性**：MySQL/PostgreSQL 分支在编译时受 `HSBA_USE_MYSQL` / `HSBA_USE_PGSQL` 控制；未编译进时对应后端调用返回 `success=0` 并给出错误信息，不会崩溃。

### 配置 JSON 流水线

把 REST 服务器（`restapi/config_bridge`）所使用的同一种反射驱动 PipelineConfig ↔ JSON 编解码以进程内 C 导出的形式暴露出来，使直接链接核心的 GUI 宿主无需 HTTP 往返即可构建配置编辑器。字段名/类型/默认值的元数据来自共享的 `param_reflect` `TypeInfo::fields` 表，并经由 `param_convert`（`FieldToAny` / `AnyToField`）收敛每个字段；只有三种被反射的种类（`const char*`、double/float、int/int64_t/enum）出现在 JSON 中。下文的 wire 级 Proto 转换器保持不变，本节是一条并列的 JSON 路径。

```c
// 1) 某工艺种类的默认 JSON，等同于 freshly initialized HsBa*ConfigDefault() 结构体
const char* HsBaGetDefaultConfigJson(HsBaPipelineKind kind);

// 2) 把调用方持有的配置结构体序列化为美化 JSON
const char* HsBaConfigToJson(HsBaPipelineKind kind, const void* cfg);

// 3) 把一个 JSON 对象解码进已存在的结构体（须预先初始化，使 const char* 字段起始为 NULL）
//    成功返回 1，无效 kind、NULL 指针或畸形 JSON 返回 0
int HsBaConfigFromJson(HsBaPipelineKind kind, const char* json, void* cfg);
```

> **字符串所有权**：`HsBaGetDefaultConfigJson` / `HsBaConfigToJson` 返回库持有的指针，仅在同线程下次调用同一函数前有效，调用方**不得**释放。`HsBaConfigFromJson` 用 `std::malloc` 把 JSON 提供的字符串写入 `cfg`；在丢弃或复用 `cfg` 前，须用 `HsBaFreeLoadedPipelineConfig` 释放（与 `HsBaLoadPipelineParams` 同一契约）。

```c
HsBaFdmPipelineConfig_t cfg = HsBaFdmConfigDefault();
const char* defaults = HsBaGetDefaultConfigJson(HSBA_PIPELINE_FDM);  // 不要 free
printf("%s\n", defaults);

cfg.layer_height = 0.2f;
const char* json = HsBaConfigToJson(HSBA_PIPELINE_FDM, &cfg);        // 不要 free

HsBaFdmPipelineConfig_t out = HsBaFdmConfigDefault();
if (HsBaConfigFromJson(HSBA_PIPELINE_FDM, json, &out)) {
    // 使用 out.layer_height / out.model_name ...
    HsBaFreeLoadedPipelineConfig(HSBA_PIPELINE_FDM, &out);
}
```

底层 Lib 函数位于 `LibHsBaSlicer/ParamStore/config_json_ops.hpp`（`DefaultConfigJson` / `ConfigToJson` / `ConfigFromJson`）；上述 Dll 入口点仅在 C ABI 与原生 `std::string` 返回类型之间做转换。C++ 接口参见 [LibHsBaSlicer 文档](../LibHsBaSlicer/README.md)。

#### 调用示例

```c
HsBaParamStoreConn_t conn = {0};
conn.backend = HSBA_PARAM_BACKEND_SQLITE;
conn.sqlite_path = "params.db";

HsBaFdmPipelineConfig_t cfg = HsBaFdmConfigDefault();
cfg.layer_height = 0.2f;
cfg.model_name = "tough_template";

// 写入（按 key upsert）
HsBaParamStoreResult_t rw = HsBaSavePipelineParams(&conn, HSBA_PIPELINE_FDM, NULL, "tough_template", &cfg);
HsBaFreeParamStoreResult(&rw);

// 读取（按 key 回填）
HsBaFdmPipelineConfig_t out = HsBaFdmConfigDefault();
HsBaParamStoreResult_t rd = HsBaLoadPipelineParams(&conn, HSBA_PIPELINE_FDM, NULL, "tough_template", &out);
if (rd.success) {
    // 使用 out.layer_height / out.model_name ...
}
HsBaFreeLoadedPipelineConfig(HSBA_PIPELINE_FDM, &out);  // 释放库 malloc 的字符串
HsBaFreeParamStoreResult(&rd);
```

### 自定义 Lua 流水线

与 FDM/SLA/SLS（阶段顺序在 C++ 中固定，Lua 只能替换个别阶段）不同，Custom 流水线的**整条工作流由 Lua 脚本决定**：C++ 侧只负责构造 Lua 环境、把全部流水线算子挂在全局表 `HsBa` 上，然后调用脚本里的入口函数。需要新增工艺时只改脚本，不必重新编译库。

```c
HsBaCustomPipelineConfig_t HsBaCreateDefaultCustomConfig(void);

HsBaCustomPipelineResult_t HsBaRunCustomPipeline(const HsBaCustomPipelineConfig_t* config,
                                                 HsBaCustomProgressCallback callback, void* user_data);

void HsBaRunCustomPipelineAsync(const HsBaCustomPipelineConfig_t* config,
                                HsBaCustomProgressCallback callback, void* user_data,
                                HsBaCustomResultCallback result_callback, void* result_user_data);

void HsBaFreeCustomPipelineResult(HsBaCustomPipelineResult_t* result);
```

#### 配置字段

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `pipeline_lua_script` | NULL | 流水线 Lua 脚本路径 |
| `pipeline_lua_source` | NULL | 内联 Lua 源码，**先于**脚本文件执行（可作为参数预置） |
| `entry_func` | NULL | 入口函数名，NULL 时为 `run_pipeline` |
| `config_json` | NULL | 任意 JSON 字符串，脚本中以 `pipeline_config` 读取 |
| `model_name` / `model_path` | NULL | 模型名与路径，脚本中以 `model_name` / `model_path` 读取 |
| `output_path` | NULL | 默认输出路径，脚本中以 `output_path` 读取 |

> `pipeline_lua_script` 与 `pipeline_lua_source` 至少提供一个。上述字段都可以通过 Proto 字节流下发，见下方 [Proto 序列化转换](#proto-序列化转换)。

#### 脚本环境

注入的全局变量：`HsBa`（算子表）、`model_name`、`model_path`、`output_path`、`pipeline_config`、`pipeline_entry`；同时可用项目注册池中的 `PolygonOperations`、`Support`、`PolygonFill`、`PathOptimize`、`Zipper`、`Cipher`、`SQLiteAdapter` 等库。

> 宿主若已通过 [`lua_policy.h`](#lua-受限策略预设脚本豁免) 收紧了进程，那么 `pipeline_lua_source`（内联文本）与不在预设目录内的 `pipeline_lua_script` 会跑在受限环境里：部分标准库、部分 `HsBa` 文件类算子与数据库/加载器注册会缺席或受限。不调策略接口时（单机 DLL 的全部历史行为）环境仍是全开的。

`HsBa` 算子（坐标单位为 mm）：

| 分组 | 算子 |
| --- | --- |
| 回报 | `progress(pct[, stage])`、`setLayers(n)`、`setOutputPath(path)` |
| 文件 | `readFile(path)`、`writeFile(path, content)` |
| 模型 | `loadModel(n, path)`、`buildCsgModel(n, script[, shape])`、`modelInfo(n)`、`translateModel`、`rotateModel`、`scaleModel`、`removeModel`、`modelNames` |
| 切片 | `layerCount(n, lh, flh)`、`layerZ(i, lh, flh)`、`slice(n, z)`、`sliceUnsafe(n, z)`、`toInt`、`toDouble` |
| 工艺 | `fill(polys[, cfg])`、`fdmSupport(layers, cfg)`、`slaSupport(layers, cfg)`、`floor(bottom, cfg)` |
| 输出 | `toGcode(layers, cfg)`、`saveSlaPackage(tbl)`、`saveSlsPackage(tbl)`、`renderImage(polys, w, h, path)` |

入口函数返回任意真值表示成功（字符串会经 `result_string` 回传），返回 `false`/`nil` 或抛出 Lua 错误表示失败；`total_layers`、`output_path` 由脚本通过 `HsBa.setLayers()` / `HsBa.setOutputPath()` 回报。

#### Proto 方式调用

跨进程 / 跨语言场景下，不必在边界上逐个传递字符串字段：把请求序列化成 `custom_pipe_config` 的 wire 字节，接收端用 C 接口还原成配置结构后照常执行，再把结果转成 `custom_pipe_result` 字节回传。

```c
#include "pipeline_convert.h"

// 1. 收到对端发来的 custom_pipe_config 字节
HsBaCustomPipelineConfig_t cfg = HsBaCustomConfigDefault();
if (!HsBaCustomConfigFromProtoBytes(buf, size, &cfg)) { /* 解析失败 */ }

// 2. 与直接赋值字段的调用方式完全一致
HsBaCustomPipelineResult_t r = HsBaRunCustomPipeline(&cfg, OnProgress, NULL);

// 3. 释放反序列化出的字符串，并把结果回传
HsBaFreeCustomConfigStrings(&cfg);
void* out_buf = NULL; int out_size = 0;
HsBaCustomResultToProtoBytes(&r, &out_buf, &out_size);  /* 发送 out_buf[0, out_size) */
free(out_buf);
HsBaFreeCustomPipelineResult(&r);
```

流水线定义本身（阶段顺序、算子组合）仍留在 Lua 脚本里，Proto 只负责运送脚本路径 / 内联源码与模型、输出等入参；因此 `custom_pipe_config` 字段比 FDM/SLA/SLS 少得多。内联源码字段 `pipeline_lua_source` 可以携带整条流水线，实现“无文件部署”。

### 切削磨后处理流水线

减材后处理：把打印件扫描结果与目标 CAD 比对，推出需磨除的材料带，逐层生成 2.5D 刀路。阶段逻辑在 `LibHsBaSlicer/Pipeline/machine_pipeline.hpp`，详见 **[machine_pipeline.md](./machine_pipeline.md)**。

```c
HsBaMachinePipelineConfig_t HsBaCreateDefaultMachineConfig(void);

HsBaMachinePipelineResult_t HsBaRunMachinePipeline(const HsBaMachinePipelineConfig_t* config,
                                                   HsBaMachineProgressCallback callback, void* user_data);

void HsBaRunMachinePipelineAsync(const HsBaMachinePipelineConfig_t* config,
                                 HsBaMachineProgressCallback callback, void* user_data,
                                 HsBaMachineResultCallback result_callback, void* result_user_data);

void HsBaFreeMachinePipelineResult(HsBaMachinePipelineResult_t* result);
```

#### 配置字段

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `model_name` / `model_path` | NULL | 目标（成品）模型池名 / 文件，池名优先；`model_path` 也是 REST 上传落点 |
| `scan_name` / `scan_path` | NULL | 实测点云池名 / 文件（XYZ/VDB/PLY）；不给则只磨名义余量 |
| `stock_allowance` | 0.2 | 磨完保留的表面余量 (mm) |
| `layer_height` | 0.3 | 每层切深 (mm)，磨削无首层特例 |
| `cutter_diameter` / `stepover` | 6.0 / 2.0 | 刀直径 / 行距 (mm)，行距夹到≤刀半径 |
| `strategy` | `HSBA_MACHINE_RING` | RING（向内环切）/ ZIGZAG（45° 往复） |
| `axis` | `HSBA_MACHINE_AXIS_Z` | 分层法向 Z / X / Y |
| `voxel_size` / `outlier_k` | 0.0 / 0 | 重建体素边长（0 = 自动估计）/ 离群剔除邻居数（0 = 不剔） |
| `output_path` | NULL | 刀路文件（.nc/.gcode），NULL 时取 `<model_name>_machine.nc` |
| `post_process_lua_script` | NULL | **内联 Lua 脚本文本**，注入 M3/M5/M6/G43 等 CAM 语义 |

> 结果里的 `scan_point_count` / `removed_volume` 描述本次计划，`output_path` 是刀路文件（非 `export_path`）。
> 无点云后端的构建（`HSBA_COPL=OFF` 或缺 OpenVDB）仍可序列化与提交，只在真正给了点云时返回 NotSupported 类错误。

### 上色镀层后处理流水线

非减材后处理：零件按高度分区，生成随形连续枪路与可选的逐层区域掩膜图；区域可指名颜色，此时颜色源（.obj+MTL / .ply）里的面颜色会被拆成每通道一套掩膜图。阶段逻辑在 `LibHsBaSlicer/Pipeline/coating_pipeline.hpp`，详见 **[coating_pipeline.md](./coating_pipeline.md)**。

```c
HsBaCoatingPipelineConfig_t HsBaCreateDefaultCoatingConfig(void);

HsBaCoatingPipelineResult_t HsBaRunCoatingPipeline(const HsBaCoatingPipelineConfig_t* config,
                                                   HsBaCoatingProgressCallback callback, void* user_data);

void HsBaRunCoatingPipelineAsync(const HsBaCoatingPipelineConfig_t* config,
                                 HsBaCoatingProgressCallback callback, void* user_data,
                                 HsBaCoatingResultCallback result_callback, void* result_user_data);

void HsBaFreeCoatingPipelineResult(HsBaCoatingPipelineResult_t* result);
```

#### 配置字段

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `model_name` / `model_path` | NULL | 零件模型池名 / 文件，池名优先 |
| `mode` | `HSBA_COAT_PAINT` | PAINT（喷漆）/ PLATING（镀层，轮廓按厚度增长）/ INKJET_MASK（喷墨，强制出掩膜图） |
| `coat_thickness` | 0.02 | 名义镀层厚度 (mm) |
| `zones_json` | NULL | `[{"name":..,"offset":..,"z_from":..,"z_to":..,"color":..}]`；NULL = 全区，坏条目只跳过 |
| `color_source_path` | NULL | 颜色源（.obj 需同目录 .mtl、带色的 .ply，装了 cgltf 时还可 .glb/.gltf）；NULL 时回落 `model_path` |
| `spray_pitch` / `spray_standoff` | 4.0 / 20.0 | 枪路高度间距 / 喷距 (mm) |
| `spray_axis` | `HSBA_MACHINE_AXIS_Z` | 枪体接近轴 Z / X / Y |
| `samples_per_turn` | 64 | 每圈重采样点数（≥ 3） |
| `robot_brand` | NULL | `ABB` / `KUKA` / `FANUC`（大小写不敏感），无法识别回落 ABB |
| `output_path` | NULL | 机器人程序路径，NULL 时取 `<model_name>_coating.txt` |
| `export_mask_images` | 1 | 1 = 在程序旁的 `<名>_masks/` 逐层写 `layer_%04d.png` |
| `export_lua_script` | NULL | Lua 导出脚本**文件路径**，需定义 `export_coating()` |

> 结果的 `zone_count` / `coat_volume` / `mask_dir` 分别给出生效分区数、镀层体积预算与掩膜图目录；未出掩膜图时 `mask_dir` 为 `NULL`。`color_channel_count` 给出写在 `mask_dir` 下的分色通道数（无颜色时为 0）。

### Proto 序列化转换

提供 C 结构体与 Protobuf 序列化字节之间的双向转换，适用于跨进程 / 跨语言通信场景。所有输出缓冲区由 `malloc` 分配，调用方负责 `free`。

```c
// FDM
int HsBaFdmConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaFdmPipelineConfig_t* config);
int HsBaFdmConfigToProtoBytes(const HsBaFdmPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaFdmResultFromProtoBytes(const void* proto_data, int proto_size, HsBaFdmPipelineResult_t* result);
int HsBaFdmResultToProtoBytes(const HsBaFdmPipelineResult_t* result, void** out_data, int* out_size);

// SLA
int HsBaSlaConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaSlaPipelineConfig_t* config);
int HsBaSlaConfigToProtoBytes(const HsBaSlaPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaSlaResultFromProtoBytes(const void* proto_data, int proto_size, HsBaSlaPipelineResult_t* result);
int HsBaSlaResultToProtoBytes(const HsBaSlaPipelineResult_t* result, void** out_data, int* out_size);

// SLS
int HsBaSlsConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaSlsPipelineConfig_t* config);
int HsBaSlsConfigToProtoBytes(const HsBaSlsPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaSlsResultFromProtoBytes(const void* proto_data, int proto_size, HsBaSlsPipelineResult_t* result);
int HsBaSlsResultToProtoBytes(const HsBaSlsPipelineResult_t* result, void** out_data, int* out_size);

// SLM
int HsBaSlmConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaSlmPipelineConfig_t* config);
int HsBaSlmConfigToProtoBytes(const HsBaSlmPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaSlmResultFromProtoBytes(const void* proto_data, int proto_size, HsBaSlmPipelineResult_t* result);
int HsBaSlmResultToProtoBytes(const HsBaSlmPipelineResult_t* result, void** out_data, int* out_size);

// LOM
int HsBaLomConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaLomPipelineConfig_t* config);
int HsBaLomConfigToProtoBytes(const HsBaLomPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaLomResultFromProtoBytes(const void* proto_data, int proto_size, HsBaLomPipelineResult_t* result);
int HsBaLomResultToProtoBytes(const HsBaLomPipelineResult_t* result, void** out_data, int* out_size);

// 3DP
int HsBaTdpConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaTdpPipelineConfig_t* config);
int HsBaTdpConfigToProtoBytes(const HsBaTdpPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaTdpResultFromProtoBytes(const void* proto_data, int proto_size, HsBaTdpPipelineResult_t* result);
int HsBaTdpResultToProtoBytes(const HsBaTdpPipelineResult_t* result, void** out_data, int* out_size);

// WAAM
int HsBaWaamConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaWaamPipelineConfig_t* config);
int HsBaWaamConfigToProtoBytes(const HsBaWaamPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaWaamResultFromProtoBytes(const void* proto_data, int proto_size, HsBaWaamPipelineResult_t* result);
int HsBaWaamResultToProtoBytes(const HsBaWaamPipelineResult_t* result, void** out_data, int* out_size);

// File Transfer
int HsBaFileTransferConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaFileTransferPipelineConfig_t* config);
int HsBaFileTransferConfigToProtoBytes(const HsBaFileTransferPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaFileTransferResultFromProtoBytes(const void* proto_data, int proto_size, HsBaFileTransferPipelineResult_t* result);
int HsBaFileTransferResultToProtoBytes(const HsBaFileTransferPipelineResult_t* result, void** out_data, int* out_size);

// 切削磨后处理
int HsBaMachineConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaMachinePipelineConfig_t* config);
int HsBaMachineConfigToProtoBytes(const HsBaMachinePipelineConfig_t* config, void** out_data, int* out_size);
int HsBaMachineResultFromProtoBytes(const void* proto_data, int proto_size, HsBaMachinePipelineResult_t* result);
int HsBaMachineResultToProtoBytes(const HsBaMachinePipelineResult_t* result, void** out_data, int* out_size);

// 上色镀层后处理
int HsBaCoatingConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaCoatingPipelineConfig_t* config);
int HsBaCoatingConfigToProtoBytes(const HsBaCoatingPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaCoatingResultFromProtoBytes(const void* proto_data, int proto_size, HsBaCoatingPipelineResult_t* result);
int HsBaCoatingResultToProtoBytes(const HsBaCoatingPipelineResult_t* result, void** out_data, int* out_size);

// Custom Lua 流水线
int HsBaCustomConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaCustomPipelineConfig_t* config);
int HsBaCustomConfigToProtoBytes(const HsBaCustomPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaCustomResultFromProtoBytes(const void* proto_data, int proto_size, HsBaCustomPipelineResult_t* result);
int HsBaCustomResultToProtoBytes(const HsBaCustomPipelineResult_t* result, void** out_data, int* out_size);

// 内存释放
void HsBaFreeFdmConfigStrings(HsBaFdmPipelineConfig_t* config);
void HsBaFreeSlaConfigStrings(HsBaSlaPipelineConfig_t* config);
void HsBaFreeSlsConfigStrings(HsBaSlsPipelineConfig_t* config);
void HsBaFreeSlmConfigStrings(HsBaSlmPipelineConfig_t* config);
void HsBaFreeLomConfigStrings(HsBaLomPipelineConfig_t* config);
void HsBaFreeTdpConfigStrings(HsBaTdpPipelineConfig_t* config);
void HsBaFreeWaamConfigStrings(HsBaWaamPipelineConfig_t* config);
void HsBaFreeFileTransferConfigStrings(HsBaFileTransferPipelineConfig_t* config);
void HsBaFreeCustomConfigStrings(HsBaCustomPipelineConfig_t* config);
void HsBaFreeMachineConfigStrings(HsBaMachinePipelineConfig_t* config);
void HsBaFreeCoatingConfigStrings(HsBaCoatingPipelineConfig_t* config);
```

> Proto 消息定义位于 `proto/` 目录（`fdm_pipeline.proto`、`sla_pipeline.proto`、`sls_pipeline.proto`、`slm_pipeline.proto`、`lom_pipeline.proto`、`tdp_pipeline.proto`、`waam_pipeline.proto`、`file_transfer_pipeline.proto`、`custom_pipeline.proto`、`machine_pipeline.proto`、`coating_pipeline.proto`），支持 C++/C#/Java/Python/PHP 多语言输出。
>
> `HsBaCustomResultFromProtoBytes` 得到的结果字符串同样由 `malloc` 分配，请使用 `HsBaFreeCustomPipelineResult()` 释放（Custom 没有单独的 ResultStrings 释放函数）。
>
> **C++ 调用方注意**：`DllHsBaSlicer` 内部已经链了一份 `HsBaSlicerProto`，不要把生成的 `.pb.cc` 再链进同一个进程，否则 protobuf 会因同名 proto 文件重复注册（`File already exists in database`）在启动时终止进程。纯 C++ 集成请直接使用 C 结构体，或改走 `LibHsBaSlicer` / `ModuleHsBaSlicer` 层；跨语言调用方（C# / Python / Java 用自己的 protobuf 运行库）不受影响，`samples/Custom/` 的示例 4 就是按这种方式只手拼 wire 字节。

### 版本信息

```c
char* HsBaGetVersionJson(void);   // 用 HsBaFreeVersionString 释放
char* HsBaGetVersionXml(void);
void  HsBaFreeVersionString(char* str);
```

### Lua 扩展函数注册

在流水线运行前注册外部 Lua 函数，各阶段创建 Lua 环境时自动注入：

```c
typedef void (*HsBaLuaRegFn)(lua_State*);

void HsBaAdd2DFunction(HsBaLuaRegFn func);       // 2D（Support、Fill、SLA Output）
void HsBaAdd3DFunction(HsBaLuaRegFn func);       // 3D（Slice、Support）
void HsBaAddFileFunction(HsBaLuaRegFn func);     // File（SLS Output、SLA Output）
void HsBaAddEventCallback(const char* event_name, HsBaLuaRegFn func);  // 事件回调
```

示例：

```c
#include "initialize.h"
#include "lua_register.h"
#include <lua.hpp>

static int my_custom_func(lua_State* L) {
    // 自定义实现
    return 0;
}

static void register_my_functions(lua_State* L) {
    lua_register(L, "my_custom_func", my_custom_func);
}

int main(void) {
    initialize();
    HsBaAdd3DFunction(register_my_functions);  // 注册到切片/支撑阶段
    // ... 运行流水线
    return 0;
}
```

### Lua 受限策略（预设脚本豁免）

脚本来源不可信的宿主（REST 服务是最典型的一个）可以在启动时收紧 Lua 环境；单机 DLL 消费者不调用这组函数就保持历史行为，策略默认 `HSBA_LUA_POLICY_NONE` = 全开。策略**刻意不是**配置字段：`HsBaCustomPipelineConfig_t` 里没有它，请求体也无法影响它，只有宿主进程能设置。

```c
int         HsBaSetLuaPolicy(const char* policy, const char* preset_dirs);  // 0 接受，-1 档名无法识别
void        HsBaAddLuaPresetDir(const char* dir);      // 追加一个预设（可信）脚本目录
void        HsBaAddLuaDeniedDir(const char* dir);      // 标记一个永不可信的目录
int         HsBaGetLuaPolicyFlags(void);               // 当前位图
const char* HsBaGetLuaPolicyName(void);                // "open" / "standard" / "strict" / "custom"
int         HsBaGetLuaPresetDirCount(void);            // 预设目录数量
```

| 位 | 值 | 对不可信脚本屏蔽的内容 |
| --- | --- | --- |
| `HSBA_LUA_POLICY_STD` | 1 | 不开 `os`/`io`/`debug`/`package`；`load`/`loadfile`/`dofile` 来自 `base`，一并置空 |
| `HSBA_LUA_POLICY_FS` | 2 | `HsBa.readFile`/`writeFile` 限定在本次运行登记的目录 |
| `HSBA_LUA_POLICY_PACK` | 4 | `Zipper`/`Bit7zZipper` 的 `AddFile`/`Save` 同域限制 |
| `HSBA_LUA_POLICY_DB` | 8 | 不注册 SQLite/MySQL/PostgreSQL 适配器与 `ParamStore` |
| `HSBA_LUA_POLICY_DLL` | 16 | 不注册运行时 `DllLoader`（与编译期 `HSBA_NO_DLL_LOADER` 互补） |

`policy` 可取 `"open"` / `"standard"`（STD|FS|PACK，REST 默认档）/ `"strict"`（再加 DB|DLL），或上表位值的十进制字符串；NULL/"" 表示不改动位图。`preset_dirs` 是 `;` 分隔的**替换**语义，NULL/"" 保留现有列表，要追加请改用 `HsBaAddLuaPresetDir()`。返回 `-1` 时策略与列表都不变，调用方应当把它当作配置错误而不是忽略。

策略只作用于来源不可信的脚本：落在预设目录内的路径保持全功能，`pipeline_lua_source` 永远不可信，且与同一次运行的脚本路径共用一个 `lua_State`——取较弱者。判定规则、文件域边界与「这不构成沙箱」的说明见 [restapi/README.md 的 Lua 受限策略](../restapi/README.md#lua-受限策略) 与 [lua_pipeline_api.md 的受限运行环境](../lua_pipeline_api.md#受限运行环境)。

> **状态归属**：策略存放在创建 `lua_State` 的那个二进制镜像里。默认 `BUILD_SHARED_LIBS=ON` 时 Lua 环境全部在 `LibHsBaSlicer.dll` 内创建，因此这组 C ABI 只是转发层，实际写进 `LibHsBaSlicer` 导出的 `HsBa::Slicer::SetLuaPipelinePolicy()` 等桥接函数（见 [LibHsBaSlicer 模块](../LibHsBaSlicer/README.md)）；`BUILD_SHARED_LIBS=OFF` 时退化为同镜像直调。宿主不必关心这层转发，但必须在同一个进程里、任何流水线跑起来**之前**完成设置——已经在跑的 state 不会回头取新值。

```c
#include "initialize.h"
#include "lua_policy.h"

int main(void) {
    initialize();
    if (HsBaSetLuaPolicy("standard", "C:\\HsBa\\presets") != 0) { /* 配置错误，停下 */ }
    HsBaAddLuaDeniedDir("D:\\rest\\upload");   // 上传目录永不是预设根
    // ... 运行流水线
    return 0;
}
```

### C++ 事件源注册

注册 C 风格事件回调，用于监听 Zipper 压缩进度和数据库操作事件（非 Lua 环境，纯 C 回调）：

```c
// Zipper 事件回调（进度百分比 + 阶段描述）
void HsBaAddZipperEventCallback(const char* event_name, void (*func)(double, const char*));

// 数据库事件回调（键 + 值）
void HsBaAddDBEventCallback(const char* event_name, void (*func)(const char*, const char*));
```

示例：

```c
#include "initialize.h"
#include "event_source_register.h"

static void on_zip_progress(double percent, const char* stage) {
    // 处理压缩进度
}

static void on_db_event(const char* key, const char* value) {
    // 处理数据库事件
}

int main(void) {
    initialize();
    HsBaAddZipperEventCallback("zipper.on_progress", on_zip_progress);
    HsBaAddDBEventCallback("db.on_query", on_db_event);
    // ... 运行流水线
    return 0;
}
```

### GUI 支撑接口（结构化进度 / 层几何 / 作业取消）

面向图形宿主的三个头文件，签名、内存与线程契约、以及各工艺槽位映射的完整说明见
**[GUI 支撑 API](./gui_support_api.md)**，此处只列出入口：

```c
/* progress_stage.h —— 把进度文本分类成稳定枚举 */
HsBaStage_t HsBaStageFromText(const char* stage);
const char* HsBaStageName(HsBaStage_t stage);   // "slicing.layer" 等 snake_case 标识符
const char* HsBaStageLabel(HsBaStage_t stage);  // 英文显示标签

/* job_control.h —— 真正非阻塞的作业句柄 */
HsBaJobHandle HsBaSubmitJob(HsBaPipelineKind kind, const void* config,
                            HsBaProgressCallbackEx on_progress, void* progress_user_data,
                            HsBaJobDoneCallback on_done, void* done_user_data);
int HsBaCancelJob(HsBaJobHandle job);
int HsBaWaitJob(HsBaJobHandle job, long long timeout_ms);
int HsBaJobGetProgress(HsBaJobHandle job, int* percent, HsBaStage_t* stage, char* text_out, int text_cap);
int HsBaJobCopyResult(HsBaJobHandle job, HsBaJobResultView_t* out);
void HsBaReleaseJob(HsBaJobHandle job);

/* geometry_export.h —— 配置 capture_geometry=1 后可读的逐层几何 */
int HsBaGeometryLayerCount(long long geometry_id);
int HsBaGetLayerGeometry(long long geometry_id, int layer_index, HsBaLayerGeometry_t* out);
void HsBaFreeLayerGeometry(HsBaLayerGeometry_t* geom);
long long HsBaRetainGeometrySnapshot(long long geometry_id);
void HsBaReleaseGeometrySnapshot(long long geometry_id);
int HsBaGeometryPathPointCount(long long geometry_id);
int HsBaGetGeometryPath(long long geometry_id, HsBaGeometryPath_t* path);
void HsBaFreeGeometryPath(HsBaGeometryPath_t* path);
```

同步/异步入口的配置与结果结构体尾部相应新增 `capture_geometry` / `cancel_flag` / `geometry_id`
三个字段（**需重编译**，且这三个字段不进反射表，故不出现在配置 JSON / proto / 参数宽表中）。

## 回调与线程模型

```c
typedef void (*HsBaProgressCallback)(int percent, const char* stage, void* user_data);
typedef void (*HsBaResultCallback)(HsBaFdmPipelineResult_t result, void* user_data);
```

- 进度与结果回调均在**库内部工作线程**上触发，**不会**在调用方 UI 线程执行；
- 宿主（Qt/wxWidgets/Unity/UE）收到回调后，需自行调度回 UI/游戏线程再更新界面；
- `stage` 为 UTF-8 编码字符串，仅在回调期间有效，如需留存请自行拷贝；需要稳定语义时用 `HsBaStageFromText(stage)` 分类；
- 异步接口的 `config` 指针仅在调用期间被读取，返回后即可释放或复用（实现内部深拷贝，含所有字符串）；
- **`HsBaRun*PipelineAsync` 历史上等价于阻塞**：其协程执行器在返回前 join，调用线程并未解放。该行为已修正，同时`HsBaSubmitJob`提供带句柄、可取消、可轮询的真异步语义；若代码依赖“Async 会阻塞”这一旧事实，请改用 `HsBaWaitJob` 或结果回调。

## 内存管理规则

1. `HsBaCreateDefault*Config()` 返回**值类型**结构体，无需释放；字符串字段指向的内存由调用方保证生命周期；
2. 结果结构体中的 `gcode_content` / `export_path`（WAAM 为 `output_path`）/ `error_message` 由库内部分配，**必须**调用对应的 `HsBaFree*PipelineResult()` 释放；
3. 版本字符串必须用 `HsBaFreeVersionString()` 释放；
4. 模型句柄（`HsBaLoadModel` / `HsBaGetModel` / `HsBaBoolean*` / `HsBaThickSolidModel` 返回的 `void*`）必须用 `HsBaReleaseModelHandle()` 释放引用；
5. `pipeline_types.h` 还提供无 DLL 依赖的内联初始化器 `HsBaFdmConfigDefault()` / `HsBaSlaConfigDefault()` / `HsBaSlsConfigDefault()` / `HsBaSlmConfigDefault()` / `HsBaLomConfigDefault()` / `HsBaTdpConfigDefault()` / `HsBaWaamConfigDefault()` / `HsBaFileTransferConfigDefault()` / `HsBaMachineConfigDefault()` / `HsBaCoatingConfigDefault()`，便于纯头文件场景（如 P/Invoke 结构体对照）使用；
6. Proto 反序列化（`*FromProtoBytes`）产生的字符串字段由 `malloc` 分配，必须调用对应的 `HsBaFree*ConfigStrings()` 释放（Custom 结果例外，用 `HsBaFreeCustomPipelineResult()`）；`*ToProtoBytes` 产生的 `out_data` 缓冲区由调用方 `free`。
7. 作业句柄（`HsBaJobHandle`）提交时持两个引用：完成回调自动释放库引用，调用方必须对自己的引用调用一次 `HsBaReleaseJob`；`HsBaJobCopyResult` 交出的三个字符串由 `malloc` 持有，用 `HsBaFreeJobResultView()` 统一释放；
8. `HsBaGetLayerGeometry` 用单次 `malloc` 交出整块内存，所有环/坐标指针均指向其内部：**禁止逐个 `free`**，只能调用一次 `HsBaFreeLayerGeometry()`；快照本体由池按 `HSBA_GEOMETRY_POOL_MAX`（默认 4）上限回收，长时间持有预览请用 `HsBaRetainGeometrySnapshot()` / `HsBaReleaseGeometrySnapshot()` 成对管理。
9. `HsBaGetGeometryPath` 遵循同一契约：连续折线由单次 `malloc` 交出，只能调用一次 `HsBaFreeGeometryPath()`；路径与层几何住在同一快照里，因此共用引用计数、池上限与回收规则。本次运行没有连续路径时读取不付出代价：`HsBaGeometryPathPointCount()` 回 0，`HsBaGetGeometryPath()` 返回 0 且除清零外不改调用方的结构体。

## 最小示例（C/C++）

```c
#include "initialize.h"
#include "fdm_pipeline.h"

static void OnProgress(int percent, const char* stage, void* ud) { /* ... */ }

int main(void)
{
    initialize();

    HsBaFdmPipelineConfig_t cfg = HsBaCreateDefaultConfig();
    cfg.model_name  = "stanford_bunny";
    cfg.model_path  = "models/stanford_bunny.stl";
    cfg.output_path = "output/bunny.gcode";
    cfg.gcode_firmware = HSBA_GCODE_MARLIN;  // 可选: HSBA_GCODE_REPRAP, HSBA_GCODE_KLIPPER
    cfg.nozzle_temp = 210.0f;
    cfg.bed_temp    = 60.0f;

    HsBaFdmPipelineResult_t r = HsBaRunFdmPipeline(&cfg, OnProgress, NULL);
    if (r.success) { /* 使用 r.gcode_content ... */ }
    HsBaFreePipelineResult(&r);
    return 0;
}
```

## 集成指南

- **[Qt / wxWidgets 桌面框架集成](./qt_wxwidgets_integration.md)** —— CMake 链接、工作线程、进度条、信号槽 / CallAfter 调度
- **[GUI 支撑 API](./gui_support_api.md)** —— 结构化进度阶段、层几何快照、作业句柄与取消
- **[Unity / Unreal Engine 游戏引擎集成](./game_engine_integration.md)** —— C# P/Invoke、UE ThirdParty 模块、Blueprint 封装、各平台打包
- **[切削磨后处理流水线（MACHINE）](./machine_pipeline.md)** —— 阶段序列、刀路几何规则与 Lua 后处理入口
- **[上色镀层后处理流水线（COATING）](./coating_pipeline.md)** —— 分区表、枪路几何、掩膜图与机器人程序

## 相关示例

- `samples/FDM/` —— FDM 同步/异步、Lua 自定义支撑与填充完整示例
- `samples/SLA/` —— SLA 流水线与 Lua 自定义地板/支撑/导出示例
- `samples/SLS/` —— SLS 流水线与 Lua 导出示例
- `samples/SLM/` —— SLM 金属粉末床流水线与 Lua 导出示例（基础/自定义金属参数/异步）
- `samples/LOM/` —— LOM 叠层实体流水线与 Lua 导出示例
- `samples/TDP/` —— 3DP 粘结剂喷射流水线与 Lua 导出示例
- `samples/WAAM/` —— WAAM 电弧增材机器人路径导出示例
- `samples/Custom/` —— 整条流水线完全由 Lua 脚本定义的示例（FDM/SLA/内联脚本/异步/Protobuf 字节流）
- `samples/CsgModel/` —— 文本 CSG（OCCT DRAW）C ABI 工作流：图元、Tcl 参数、fuse/cut、交予 FDM 流水线及失败原因探测
- `samples/Machine/` —— 切削磨后处理示例：名义余量刀路、策略与轴选择、异步、Lua 注入 CAM 指令
- `samples/Coating/` —— 上色镀层后处理示例：分区表、镀层预算、机器人品牌、异步与自定义导出脚本
- `android/` —— Android JNI 调用示例工程
- `ios/HsBaSlicerExample/` —— iOS Swift 桥接调用示例
