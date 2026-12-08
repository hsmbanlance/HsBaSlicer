# 流水线 Lua API 参考

本文档汇总 **各类切片流水线中可直接调用的 Lua API**，面向编写 Lua 脚本的用户。它不同于「Lua 扩展函数注册」章节——后者讲的是如何从 C++ 侧*注入*新函数，而本文讲的是脚本内部*已可使用*的函数、全局变量与调用约定。

> 相关源码：`LibHsBaSlicer/Extends/lua_pipeline.cpp`（`HsBa` 算子表与自定义流水线环境）、`2D/LuaAdapter.cpp`、`2D/PolygonFill.cpp`、`support/LuaAdapter.cpp`、`LibHsBaSlicer/Path/path_optimizer.cpp`、`cipher/LuaAdapter.cpp`、`fileoperator/LuaAdapter.cpp`。

## 目录

- [两种 Lua 运行环境](#两种-lua-运行环境)
- [受限运行环境](#受限运行环境)
- [通用几何数据类型](#通用几何数据类型)
- [A. 自定义流水线环境（`HsBa` 算子表）](#a-自定义流水线环境hsba-算子表)
- [B. 通用共享库（所有环境均可用）](#b-通用共享库所有环境均可用)
- [C. 内置流水线的阶段替换脚本](#c-内置流水线的阶段替换脚本)
- [流水线可用性矩阵](#流水线可用性矩阵)
- [错误处理与已知限制](#错误处理与已知限制)
- [完整示例](#完整示例)

---

## 两种 Lua 运行环境

HsBaSlicer 中的 Lua 脚本按用途分为两类：

| 环境 | 用途 | 触发方式 | 特征 API |
|------|------|----------|----------|
| **自定义流水线（Custom Pipeline）** | 由脚本自行决定「加载→切片→支撑→填充→路径→写文件」的全部阶段与顺序 | C++ 侧调用 `run_pipeline`（或 `pipeline_entry` 指定的入口名） | 全局 `HsBa` 算子表 + 上下文全局变量 |
| **内置流水线阶段替换（Stage Hook）** | 仅替换内置流水线中某个阶段（支撑/填充/地板/导出）的算法，阶段顺序仍由 C++ 固定 | 由对应内置流水线在阶段处加载脚本并调用约定的函数 | 该阶段注入的少量全局变量 + 通用共享库 |

两类环境都会注册 [通用共享库](#b-通用共享库所有环境均可用)（`PolygonOperations`、`Support`、`PolygonFill`、`PathOptimize`、`Cipher`、`Zipper`、数据库适配器等）。区别仅在于 `HsBa` 算子表**只在自定义流水线环境**中存在。两条后处理流水线（MACHINE / COATING）的脚本入口属于第二类，见 [C.5](#c5-后处理流水线切削磨与涂层)。

---

## 受限运行环境

宿主进程可以安装一个 Lua 受限策略（REST 服务默认 `standard`，配置与预设豁免目录见
[restapi/README.md](restapi/README.md#lua-受限策略)，单机 DLL / CLI / module 消费者不调
`HsBaSetLuaPolicy()` 就仍是全开环境）。策略只作用于**来源不可信**的脚本：判定在创建
`lua_State` 的那一处完成，`ClassifyLuaTrust(脚本路径, 内联文本)` 取两者中较弱的一方。

被收紧的 state 里可用的标准库只有 `base`（减去 `load` / `loadfile` / `dofile`）、`coroutine`、
`table`、`string`、`math`、`utf8`：

| 面 | 不可信脚本 | 说明 |
|------|------|------|
| `os` / `io` / `debug` / `package` | 不存在（`nil`） | `debug` 与 `package` 必须和 `os`/`io` 一起去掉：留 `package` 就能 `require("io")` 从 `_LOADED` 装回来，留 `debug` 就能 `debug.getregistry()` 改写自身封印 |
| `require` / `load` / `loadstring` / `dofile` / `loadfile` | 不存在 | 调用它们得到 `attempt to call a nil value`，而不是静默返回 nil |
| `HsBa.readFile` / `HsBa.writeFile` | 限定在宿主为本次运行登记的目录 | 越界抛可捕获的 Lua 错误，文案 `<readFile\|writeFile> blocked by the Lua policy` |
| `Zipper:AddFile` / `:Save`、`Bit7zZipper:AddFile` / `:Save` | 同一文件域 | 归档条目读进来是一次读，归档写出去是一次写，两侧共用一套边界 |
| `SQLiteAdapter` / `MySQLAdapter` / `PostgreSQLAdapter` / `ParamStore` | `strict` 档下根本不注册 | REST 已有 `/api/params` 通道，脚本无需直连数据库 |
| `DllLoader` | `strict` 档下不注册 | 与编译期 `HSBA_NO_DLL_LOADER` 互补 |
| `HsBa` 业务算子 | 全部可用 | slice/fill/support/export 是功能本身，不在屏蔽范围 |

文件域的具体边界：`output_path` 的父目录与 `model_path` 的父目录（对 REST 作业而言就是 per-job
上传子目录与输出目录）；一个都没登记时回落到进程工作目录，所以「从不登记」并不能自我放宽。
预设目录可读不可写：脚本可以被宿主加载，不能替换宿主下次要加载的资产。
打包类入口（`ImagesPath::Save` / `LayersPath::Save` 接受内联脚本的重载）另外把**本次要写出的归档文件所在目录**
登记进域内：受限脚本可以往自己的产物里装条目，不能越过它写到别处。

来源判定规则：内联文本（`pipeline_lua_source`）永远不可信，且与同一次运行的脚本路径共享一个
state，取较弱者；只有「只给路径、且路径落在 `[lua] preset_dirs` 内」的运行才拿到全开环境。
`[upload] dir` 永不是预设根。指向预设根之外的脚本路径不会被拒绝——作业照跑，只是按不可信执行。

策略不是沙箱：Lua 无法被安全中断，`while true do end` 仍能占死一个 worker；这里屏蔽的是越权
能力，不是拒绝服务。

---

## 通用几何数据类型

所有 API 使用统一的 Lua table 表示几何数据：

| 类型 | Lua 表示 | 说明 |
|------|----------|------|
| 点 Point | `{ x = 1.0, y = 2.0 }` | 字段名固定为 `x` / `y`（单位 mm，double） |
| 多边形 Polygon | `{ {x=..,y=..}, {x=..,y=..}, ... }` | 点的有序数组，闭合轮廓 |
| 多边形集合 Polygons | `{ polygon1, polygon2, ... }` | 多边形的数组；孔洞作为独立多边形存在 |
| 层列表 Layers | `{ polygons_layer0, polygons_layer1, ... }` | 逐层的多边形集合数组 |
| 3D 点 | `{ x = .., y = .., z = .. }` | 用于 `spiralize` 返回的路径 |

> **整数化说明**：布尔/填充运算内部按整数精度处理。`HsBa.toInt` / `HsBa.toDouble` 用于在整型多边形与浮点多边形之间转换；`PolygonOperations`、`PolygonFill` 接收并返回整型化数据，`HsBa.slice` / `HsBa.fill` 返回浮点多边形表。

---

## A. 自定义流水线环境（`HsBa` 算子表）

自定义流水线是唯一拥有全局 `HsBa` 表的环境。脚本必须定义一个**入口函数**，C++ 侧调用它并据其返回值判定成败：

- 入口函数名默认为 `run_pipeline`，可由 C++ 侧的 `pipeline_entry` 全局变量覆盖。
- 返回**非空字符串** → 成功，该字符串作为结果上报 C++；返回 `true` → 成功但无结果文本；返回 `false`/`nil` 或抛出 Lua 错误 → 失败。

### A.1 C++ 注入的上下文全局变量

| 全局变量 | 类型 | 含义 |
|----------|------|------|
| `pipeline_config` | string | C++ 传入的 JSON 配置字符串（原样透传） |
| `output_path` | string | C++ 传入的默认输出路径（可能为空串） |
| `model_name` | string | C++ 传入的模型名（可能为空串） |
| `model_path` | string | C++ 传入的模型文件路径（可能为空串） |
| `pipeline_entry` | string | 入口函数名（默认 `run_pipeline`） |

> C++ 还可通过 `pipeline_lua_source` 预置一段前置脚本（prelude），在其中定义如 `machine` 等自定义全局表，随后再加载主脚本文件。

### A.2 控制与文件 IO

| 调用 | 返回 | 说明 |
|------|------|------|
| `HsBa.progress(percent[, stage])` | — | 向 C++ 上报进度百分比与阶段名 |
| `HsBa.setLayers(n)` | — | 上报总层数（回填到 C++ 结果 `total_layers`） |
| `HsBa.setOutputPath(path)` | — | 上报实际输出路径（回填到 C++ 结果 `output_path`） |
| `HsBa.readFile(path)` | string \| nil | 读取文件内容，失败返回 `nil`；受限运行只能读本次运行登记的目录与预设目录 |
| `HsBa.writeFile(path, content)` | true | 以二进制覆盖写入文件，无法打开时抛出 Lua 错误；受限运行只能写本次运行登记的目录 |

### A.3 模型管理

| 调用 | 返回 | 说明 |
|------|------|------|
| `HsBa.loadModel(name, path)` | true | 加载模型到模型池（同名已存在则复用）；失败抛出错误 |
| `HsBa.modelInfo(name)` | table | `{ bbox_min={x,y,z}, bbox_max={x,y,z}, volume }` |
| `HsBa.translateModel(name, {x,y,z})` | — | 平移模型 |
| `HsBa.rotateModel(name, {x,y,z,w})` | — | 按四元数旋转模型 |
| `HsBa.scaleModel(name, s)` 或 `(name, {x,y,z})` | — | 缩放模型（标量或逐轴） |
| `HsBa.removeModel(name)` | — | 从模型池移除 |
| `HsBa.modelNames()` | table | 返回模型池中所有模型名的数组 |
| `HsBa.buildCsgModel(name, script[, shapeName])` | true | 用 OCCT DRAW 脚本文本直接构造 B-Rep 模型并入池；失败抛出错误 |

#### 文本 CSG（`buildCsgModel`）

`script` 是 OCCT DRAW Test Harness 的命令文本，一行一条，可用 Tcl 的 `set`/`expr` 做参数代入：

```lua
HsBa.buildCsgModel("bracket", [[
  set    t 3
  box    base 60 40 $t
  pcylinder boss 8 12
  ttranslate boss 30 20 $t
  bfuse  result base boss
]])
HsBa.slice("bracket", 1.5)
```

- 已注册的几何命令：图元 `box`/`wedge`/`pcylinder`/`pcone`/`psphere`/`ptorus`；变换 `ttranslate`/`trotate`/`tscale`/`tmirror`/`tcopy`/`reset`；仓库工具 `compound`/`explode`/`orientation`/`nbshapes`/`checkshape`/`vprops`（线、面属性另为 `lprops`/`sprops`）；布尔 `bcut`/`bfuse`/`bcommon`/`bsection` 及 `bop*` 系列。
- 返回值取回 `shapeName` 指定的 DRAW 变量，缺省为 `result`；脚本结束时该变量必须已绑定 shape，否则报 `NotFoundError`。每次调用都是隔离的：本次调用新建的形状对象在返回时解绑（DRAW 把几何挂在 Tcl 变量上，取消变量即释放几何），因此脚本不会读到上一次调用留下的中间形状，反复调用也不会让几何持续驻留。但脚本用 `set` 建立的普通标量变量不在回收范围内，仍可能跨调用可见，所以变量名应当复用而不是逐次递增。
- 布尔命令的产物是 compound；需要单一实体时在脚本里 `explode`，或只取其一个子体。
- 需要 OpenCASCADE 带 Draw 模块构建（vcpkg 特性 `opencascade[tcl]`）；缺少时 CMake 配置阶段即失败（`HSBA_REQUIRE_TEXT_CSG`，默认 ON），确实不要该能力时显式设为 OFF，此时调用报 `NotSupportedError`。启用 `HSBA_BUILD_REST_API` 的构建同时将 `HSBA_ENABLE_TEXT_CSG=AUTO` 解为 OFF，这会把桥接从二进制中剔除（即使 OCCT 本身带 Draw 也一样）：服务进程根本没有 Tcl 解释器，该绑定只会报错。确实要保留时显式传 `-DHSBA_ENABLE_TEXT_CSG=ON`。
- 可直接运行的完整流水线见 `samples/Custom/scripts/my_csg_pipeline.lua`：它把 `machine.csg_script` 当作 CSG 文本的来源（未提供时用脚本自带的支架），因此调用方只需通过 `pipeline_lua_source` 注入几何描述即可，REST 的 `POST /api/jobs/custom` 也是这样提交一个不含模型文件的作业的（端到端用例见 `webui/test/e2e.test.js` 的 “builds models from text CSG”）——这些用例只对保留了文本 CSG 的服务进程跑，否则按跳过上报（它们读的是 `GET /api/health` 里的 `text_csg` 能力位）。
- **脚本不受沙箱限制**：上面取舍的只是几何命令集，解释器本身是完整的 Tcl。`exec`/`open`/`source`/`file` 等 Tcl 内建命令，以及 `readbrep`/`binsave`/`binrestore` 这些能读写文件的 DRAW 命令全部可用，一段脚本等价于一次本机 shell 调用。只能执行可信来源的脚本；Lua 环境本身也是 `luaL_openlibs` 全开的（`os.execute` 直接可用），两者信任级别相同。这也正是面对网络的构建要把 Tcl 这一半剔掉的原因——请求体不是可信脚本。

### A.4 切片

| 调用 | 返回 | 说明 |
|------|------|------|
| `HsBa.layerCount(name, layerHeight, firstLayerHeight)` | int | 依据模型高度与层高计算总层数 |
| `HsBa.layerZ(index0based, layerHeight, firstLayerHeight)` | number | 第 `index`（0 基）层的 Z 高度 |
| `HsBa.slice(name, z)` | polygons | 在高度 `z` 处切片，返回安全闭合轮廓（浮点多边形） |
| `HsBa.sliceUnsafe(name, z)` | polygons | 归一化的非安全切片，可能丢弃开口轮廓 |

### A.5 坐标转换与填充

| 调用 | 返回 | 说明 |
|------|------|------|
| `HsBa.toInt(polygons)` | polygons | 浮点多边形 → 整型多边形 |
| `HsBa.toDouble(intPolygons)` | polygons | 整型多边形 → 浮点多边形 |
| `HsBa.fill(polygons[, cfg])` | polygons | 填充。`cfg = { spacing=0.4, mode="zigzag"\|"line"\|"simpleZigzag", angle=45.0, borderCount=0 }`；`borderCount>0` 时生成壁厚+填充 |

### A.6 支撑与地板

| 调用 | 返回 | 说明 |
|------|------|------|
| `HsBa.fdmSupport(layers, cfg)` | layers | 逐层 FDM 支撑。`cfg` 字段见下 |
| `HsBa.slaSupport(layers, cfg)` | layers | 逐层 SLA 支撑 |
| `HsBa.floor(bottomPolygons, cfg)` | polygons | 生成 SLA 底部地板/raft |

`fdmSupport` / `slaSupport` 的 `cfg` 常用字段：`overhang_angle`(45)、`layer_height`(0.2)、`support_gap`(0.5)、`support_diameter`(2.0)、`support_density`(0.3)、`support_pattern`(int)、`tree_branch_angle`(30)、`tree_max_branch_radius`(5)、`honeycomb_cell_size`(5)。FDM 额外支持 `interface_layers`、`interface_density`；SLA 额外支持 `tip_diameter`、`raft_thickness`。

`floor` 的 `cfg` 字段：`raft_offset`、`border_width`、`fill_spacing`、`fill_angle_deg`、`border_count`、`use_convex_hull`、`concave_hull_points`。

### A.7 路径与 G-code

| 调用 | 返回 | 说明 |
|------|------|------|
| `HsBa.spiralize(sections[, cfg])` | path | 将逐层闭合轮廓化为单一连续 3D 螺旋路径（{x,y,z} 数组）。`cfg = { layerHeight=0.4, startZ=0, zHeights={...} }`（`zHeights` 优先）。适用于 FDM/WAAM/3DP 连续挤出 |
| `HsBa.toGcode(layers, cfg)` | string | 生成 G-code。`layers` 每元素为 `{ outlines=, fills=, supports=, zHeight= }`；`cfg = { layerHeight, lineWidth, printSpeed, travelSpeed, extrusionMultiplier, firmware="marlin"\|"reprap"\|"klipper", nozzleDiameter, filamentDiameter, nozzleTemp, bedTemp, retractLength, retractSpeed }` |

### A.8 打包与导出

| 调用 | 返回 | 说明 |
|------|------|------|
| `HsBa.saveSlsPackage(tbl)` | bool | 打包 SLS 导出。`tbl = { outlines=layers, zHeights={...}, config="json", output="x.zip", script="export.lua", func="export_sls" }`（`output`、`script` 必填，`func` 默认 `export_sls`） |
| `HsBa.saveWaamPackage(tbl)` | bool[, err] | 打包 WAAM 机器人程序。`tbl = { outlines=layers, zHeights={...}, weld={current,voltage,wireFeedSpeed,gasFlowRate,travelSpeed,process}, robotType=0, beadWidth=1.2, config="json", output="x.txt", script=, func="export_waam" }`（`output` 必填） |
| `HsBa.saveSlaPackage(tbl)` | bool | 打包 SLA 图像。`tbl = { outlines=layers, supports=layers, floor=polygons, config="json", output="x.zip", imageWidth, imageHeight, imageExtension=".png" }`（`output` 必填） |
| `HsBa.renderImage(polygons, width, height, path)` | bool | 将多边形渲染为图像文件 |

---

## B. 通用共享库（所有环境均可用）

以下全局库在**自定义流水线与内置阶段脚本中均可调用**。

### B.1 `PolygonOperations`（2D 布尔与构造）

| 函数 | 说明 |
|------|------|
| `booleanOperation(a, b, op)` | 通用布尔运算，`op` 为 union/intersection/difference/xor |
| `union(a, b)` / `intersection(a, b)` / `difference(a, b)` / `xor(a, b)` | 并/交/差/异或 |
| `offsetOperation(polys, delta)` | 内外偏移（delta 正为外扩） |
| `convexHullOperation(polys)` / `concaveHullOperation(polys[, ...])` | 凸包 / 凹包 |
| `area(polygon)` | 计算面积 |
| `makeRectangle(xmin, ymin, xmax, ymax)` | 生成矩形 |
| `makeCircle(cx, cy, r)` | 生成圆形 |
| `makeEllipse(...)` | 生成椭圆 |
| `makeRegularPolygon(...)` | 生成正多边形 |
| `textToPolygons(...)` | 文本转多边形轮廓 |

> `dumpPolygon` / `dumpPolygons` 仅在启用 `HSBA_POLYGON_DUMP` 编译时可用。

### B.2 `PolygonFill`（填充算法）

`offsetFill` / `lineFill` / `simpleZigzagFill` / `zigzagFill` / `compositeOffsetFill` / `hybridFill` / `offsetOnly` —— 输入整型多边形集合与间距/角度参数，返回填充路径多边形。
`randomizeStartPoints(polys, seed?, opts?)` —— 将闭合轮廓与偏置路径的起点旋转到周长上均匀采样的随机点（在所选边上插入新的分裂顶点，不限于原顶点；保持顶点顺序、环绕方向与闭合形式，顶点数 +1）；`seed` 省略时用随机种子，可按层传入 seed 实现层间起点错开；`opts.min_separation` 约束不同环起点之间的最小距离（整型坐标单位），用于错开嵌套环的接缝。

### B.3 `PathOptimize`（路径顺序优化）

| 调用 | 说明 |
|------|------|
| `PathOptimize.new()` | 创建优化器对象，方法：`addRegion(id, paths)`、`addPolygons(id, polys)`、`addRoute(...)`、`optimizeOrder()`、`buildPaths()`、`buildPolygons()`、`getFullGraph()`、`getExpandedGraph()`、`setCustomTour(...)` |
| `PathOptimize.optimizeRegions(regions)` | 填充结果模式一键优化，返回完整填充路径 |
| `PathOptimize.optimizePolygons(regions)` | 多边形模式一键优化（填充前执行），返回优化顺序的多边形集合 |

优化器对象额外暴露**全组合图**，供用户用 Lua 设计任意路径优化算法：

| 调用 | 说明 |
|------|------|
| `opt:getFullGraph()` | 区域级全组合图：`{vertices={id..}, distMatrix={{代价..}..}（不可达为 false），edges={{from,to,cost}..}, areaCount}`，即所有区域两两的门禁感知最短路径代价 |
| `opt:getExpandedGraph()` | 门级展开图：`{vertices={{areaId,gateId,isExit}..}, edges={{from,to,weight}..}（1 基下标）, vertexCount, edgeCount}` |
| `opt:setCustomTour(tour[, entryGates])` | 反馈用户计算的顺序（区域 id 数组）与可选 `{[areaId]=门禁下标}` 映射，随后 `buildPaths()`/`buildPolygons()` 复用该顺序、跳过内置遗传 TSP |

> 示例脚本 `tests/PolygonFill/custom_tsp.lua` 演示了最近邻贪心与暴力枚举 TSP 两种自定义算法。

### B.4 `Support`（支撑生成工具）

| 调用 | 说明 |
|------|------|
| `Support.new_plane()` / `new_tree()` / `new_honeycomb()` / `new_sla()` | 创建对应类型的支撑生成器 |
| `Support.new_lua(path, func)` / `new_lua_file(...)` | 基于 Lua 脚本的自定义支撑生成器 |
| `Support.generate(obj, current_layer, prev_layer, layer_height, cfg)` | 用指定生成器生成支撑，返回多边形 |
| `Support.detect_overhang(current, prev, height, angle)` | 检测悬垂区域 |
| `Support.default_config()` | 返回默认支撑配置表 |

### B.5 `Cipher`（编解码）

`Cipher.base64_encode(s)` / `base64_decode(s)` / `hex_encode(s)` / `hex_decode(s)`。

### B.6 `Zipper` / `Bit7zZipper`（压缩打包）

| 调用 | 说明 |
|------|------|
| `Zipper.new()` | 创建 zip 打包对象 |
| `z:AddFile(name, path)` | 添加磁盘文件 |
| `z:AddByteFile(name, data)` | 添加内存字节内容 |
| `z:Save(path)` | 写出压缩包 |
| `Bit7zZipper.new(format, dll_path)` | 7z 格式压缩，`format` ∈ `Zip`/`SevenZip`/`XZ`/`BZIP2`/`GZIP`/`TAR`/`TarGz`/`TarXz`（需编译启用 `HSBA_USE_BIT7Z`）；`TarGz`/`TarXz` 可在一次 `Save` 调用中直接生成 `.tar.gz`/`.tar.xz` 压缩包 |

### B.7 数据库适配器（`SQLiteAdapter` / `MySQLAdapter` / `PostgreSQLAdapter`）

三者方法一致（MySQL/PostgreSQL 需编译启用对应宏）：

```lua
local db = SQLiteAdapter.new()
db:Connect("path_or_dsn")
db:CreateTable("...")          -- 或 db:Execute("SQL...")
db:Insert("table", {col = val})
db:Update("table", {col = val}, "where...")
local rows = db:Query("SELECT ...")   -- 返回行数组
db:Delete("table", "where...")
```

方法：`Connect`、`Execute`、`Query`、`Insert`、`Update`、`Delete`、`CreateTable`。

### B.8 `ParamStore`（参数持久化）

基于反射的流水线配置存取。`ParamStore.new(...)` 创建实例，实例方法：`EnsureSchema`、`SetCryptoKey`、`Save`、`Load`、`List`、`Update`、`Delete`。`SetCryptoKey(password)` 启用静态加密：口令非空时，`Save`/`Update` 将整份配置以 AES-256-CBC 加密存入 `param_blob`，`Load` 自动解密；传 `nil`/`""` 则禁用并保持明文行为。

---

## C. 内置流水线的阶段替换脚本

内置流水线在特定阶段加载用户脚本以替换默认算法。**每个阶段注入不同的全局变量、约定不同的入口函数**。

### C.1 支撑阶段（FDM/SLA 自定义支撑）

由 `LuaSupport` 环境提供，注入全局变量：

| 全局变量 | 类型 | 含义 |
|----------|------|------|
| `current_layer` | polygons | 当前层多边形 |
| `prev_layer` | polygons | 上一层多边形（首层为空） |
| `layer_height` | number | 层高（mm） |
| `config` | table | 支撑配置（字段同 [A.6](#a6-支撑与地板)） |

- **约定入口函数**：`generate_support()`，返回支撑截面多边形表（格式同 `current_layer`）。
- 可用库：`PolygonOperations`、`Support`，以及 C++ 注入的 2D/3D 扩展函数池。
- 结果也可通过全局 `support_polys` 返回。

### C.2 填充阶段

- **约定入口函数**：`generate_fill(current_layer)`——当前层多边形以**参数**传入（已扣除壁厚区域），返回填充多边形表。
- 该阶段**不注入任何全局变量**（无层号/配置），请使用脚本内默认值。
- 脚本 chunk 只定义函数，**不要末尾自调用**。
- 可用库：`PolygonOperations`、`PolygonFill`、`PathOptimize`。

### C.3 地板阶段（SLA）

- 可用库：`PolygonOperations`、`PolygonFill`。
- 用于自定义 SLA 底部地板/raft 生成逻辑。

### C.4 导出阶段（SLS / SLA / SLM / LOM / 3DP / WAAM）

导出脚本在打包阶段被调用，注入全局变量：

| 全局变量 | 类型 | 含义 |
|----------|------|------|
| `config` | table | `{ path="config.json", configStr="<JSON 内容>" }` |
| `images` | array | 每元素为 `{ path="layers/N.json", data="<多边形 JSON>" }` |
| `output_path` | string | 输出文件路径 |

- **约定入口函数**：SLS 为 `export_sls()`（默认函数名，可由 `func` 字段覆盖），WAAM 为 `export_waam()`，其余按各工艺导出约定。
- 返回值：table `{ success = true/false, export_path = "..." }`。
- 可用库：`Zipper`、`Cipher`、`Bit7zZipper`（可选）、`SQLiteAdapter`/`MySQLAdapter`/`PostgreSQLAdapter`、`ParamStore`。

> **常见陷阱**：导出脚本返回值类型错误（例如误返回非预期结构）会导致 zip 文件被覆盖或写空；请严格返回 `{ success=..., export_path=... }`，并保证内部对象方法名大小写与 C++ 绑定一致。

### C.5 后处理流水线（切削磨与涂层）

两条后处理流水线各有一个脚本入口，但**传入形态不同**：一个是内联源码文本，一个是脚本文件路径。

| 入口 | 配置字段 | 传入形式 | 执行方 | 注入的全局变量 |
|------|----------|----------|--------|----------------|
| 刀路后处理 | `HsBaMachinePipelineConfig_t.post_process_lua_script` | **脚本源码文本**（内联） | `PointsPath::ToString(script, {})` | `points`（每项 `type` / `p1` / `center` / `velocity` / `extrusion`）、`startPoint`（`x` / `y` / `z`）、`units`（`"mm"` / `"inch"`） |
| 涂层导出 | `HsBaCoatingPipelineConfig_t.export_lua_script` | **脚本文件路径** | `RobotPath::Save(out, scriptFile, "export_coating")` | `funcName`（恒为 `"export_coating"`）、`points`（每项 `end` / `middle` / `velocity` / `type`） |

- `type` 文本来自各自的枚举：`PointsPath` 为 `G0` / `G1` / `G2` / `G3` / `G17`…（切削磨只发 `G0` 快移与 `G1` 切削，`extrusion` 恒为 0），`RobotPath` 为 `MoveJ` / `MoveL` / `MoveC`。
- 取回程序文本的优先级固定：**chunk 直接 `return` 一个字符串**优先，其次读全局 `result`；两者都不是字符串则视为空串。空串的处置随流水线而定：MACHINE 报 `the post-process Lua script returned no program text` 且**不写空文件**，COATING 不报错，会把空文本直接落盘。
- 文件脚本的约定写法与 SLS / WAAM 一致：先 `function export_coating() ... end`，**末尾 `return export_coating()`**——`RobotPath::Save` 只执行 chunk，不会自动调用 `funcName`。
- 涂层侧没有首层 / 单位类全局变量：高度与速度已在 C++ 层按 `spray_pitch` / `spray_standoff` / `travel_velocity` / `spray_velocity` 算好，脚本只做文本映射。
- 两个环境都可用 [通用共享库](#b-通用共享库所有环境均可用)；`HsBa` 算子表**不可用**（这不是 Custom 流水线）。

---

## 流水线可用性矩阵

| API | Custom 自定义流水线 | 内置阶段脚本 |
|-----|:-------------------:|:------------:|
| `HsBa` 算子表 | ✅（完整） | ❌ |
| 上下文全局（`pipeline_config` 等） | ✅ | ❌ |
| `PolygonOperations` | ✅ | ✅（支撑/填充/地板/导出视阶段而定） |
| `Support` | ✅ | ✅（支撑阶段） |
| `PolygonFill` | ✅ | ✅（填充/地板阶段） |
| `PathOptimize` | ✅ | ✅（填充阶段） |
| `Cipher` | ✅ | ✅（导出阶段） |
| `Zipper` / `Bit7zZipper` | ✅ | ✅（导出阶段） |
| `SQLiteAdapter` / `MySQLAdapter` / `PostgreSQLAdapter` | ✅ | ✅（导出阶段） |
| `ParamStore` | ✅ | ✅（导出阶段） |
| 后处理路径脚本全局（`points` / `startPoint` / `units` / `funcName`） | ❌ | ✅（仅 MACHINE / COATING 的脚本入口，见 [C.5](#c5-后处理流水线切削磨与涂层)） |

> `MySQLAdapter`、`PostgreSQLAdapter`、`Bit7zZipper` 分别在启用 `HSBA_USE_MYSQL`、`HSBA_USE_PGSQL`、`HSBA_USE_BIT7Z` 时注册。

---

## 错误处理与已知限制

绑定层（`2D/`、`support/`、`cipher/`、`fileoperator/`、`utils/`、`LibHsBaSlicer/Extends/`）在出错时一律以 **Lua 错误**上报，而不是返回 `false`/`nil`。错误消息的文本布局与 `luaL_error` 完全一致（带 `文件:行号: ` 前缀）。

- 脚本侧必须用 `pcall` / `xpcall` 包裹可能失败的调用，或依赖流水线阶段自身的错误捕获；用 `if not x then` 判空是捕不到错误的。
- 报错不会回滚：抛出 Lua 错误的那一次 C 调用里，已经产生的副作用（已写入的参数、已追加的压缩包条目、已建立的数据库连接）均不会撤销，脚本需自行判定失败后的状态并重新初始化。
- 脚本内主动报错只用标准 `error()`，绑定层没有另外的报错接口。

### 已知的调用限制

| 现象 | 影响 | 建议 |
|------|------|------|
| 对象方法的 self 校验依赖 `lua_topointer`，它**只对 `nil`/数字/布尔返回 NULL**，对 table 会返回真指针 | 用 table 冒充对象句柄（如 `AnyObject.cast_int({})`）会通过空指针检查，随后被当作 C++ 对象指针解释，属于未定义行为而不是报错 | self 必须是 `XXX.new()` 的返回值；入参类型校验目前只在 `new_*` 一侧完成 |
| `ParamStore` 全局表只暴露 `new`，`Save/Load/Update/List/Delete` 只挂在实例 metatable 上 | `ParamStore.Save(nil, ...)` 这类 nil-self 路径无法从脚本触达；表名无法识别时抛 `unknown config table '...'` | 通过实例调用；表名使用短标签（`fdm`）或默认表名（`hsba_param_fdm`） |
| `HsBa.toGcode` 失败只表现为 Lua 错误，不存在“返回 `nil`/`false`”的分支 | `if not gcode then` 永不为真，误用它会把失败当成成功 | 需要判断失败请用 `pcall` |

---

## 完整示例

一个最小可运行的自定义流水线脚本：

```lua
-- my_pipeline.lua —— 由 Lua 完全驱动的流水线
function run_pipeline()
    local name = (model_name and #model_name > 0) and model_name or "part"
    local path = (model_path and #model_path > 0) and model_path or "models/bunny.stl"
    local out  = (output_path and #output_path > 0) and output_path or "output/part.gcode"

    HsBa.progress(1, "加载模型")
    HsBa.loadModel(name, path)
    local info  = HsBa.modelInfo(name)
    local zbase = info.bbox_min.z

    local lh, flh = 0.2, 0.25
    local layers  = HsBa.layerCount(name, lh, flh)
    HsBa.setLayers(layers)

    local outlines, fills, zs = {}, {}, {}
    for i = 0, layers - 1 do
        local z = HsBa.layerZ(i, lh, flh)
        local polys = HsBa.slice(name, zbase + z)
        outlines[i + 1] = polys
        zs[i + 1]       = z
        fills[i + 1]    = HsBa.fill(polys, { spacing = 0.4, angle = 45, mode = "zigzag", borderCount = 2 })
    end

    local path_layers = {}
    for i = 1, layers do
        path_layers[i] = { outlines = outlines[i], fills = fills[i], supports = {}, zHeight = zs[i] }
    end

    local gcode = HsBa.toGcode(path_layers, {
        layerHeight = lh, lineWidth = 0.45, printSpeed = 60, travelSpeed = 150,
        firmware = "marlin", nozzleDiameter = 0.4, filamentDiameter = 1.75,
    })

    HsBa.writeFile(out, gcode)
    HsBa.setOutputPath(out)
    HsBa.removeModel(name)
    HsBa.progress(100, "完成")

    return string.format("完成：%d 层 → %s", layers, out)
end
```

各工艺内置流水线的阶段脚本示例可参考仓库：`samples/Custom/scripts/`、`samples/FDM/scripts/`、`samples/SLA/scripts/`、`samples/SLS/scripts/`、`samples/WAAM/scripts/` 等目录下的 `.lua` 脚本。
