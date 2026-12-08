#pragma once
#ifndef HSBA_SLICER_PIPELINE_TYPES_H
#define HSBA_SLICER_PIPELINE_TYPES_H

/**
 * @file pipeline_types.h
 * @brief Standalone C-compatible type definitions for all pipeline configs/results.
 *
 * This header is intentionally free of HSBA_SLICER_API / dllexport.h so that
 * downstream modules (e.g. convert) can use the struct definitions without
 * depending on the DllHsBaSlicer shared library.
 */

#ifdef __cplusplus
extern "C"
{
#endif  // __cplusplus

    /* ========================================================================
     *  Common Progress Types
     * ====================================================================== */

    /**
     * @brief Stable pipeline stage identifiers for GUI progress displays.
     *
     * The human readable stage text handed to HsBaProgressCallback is kept as-is
     * for backward compatibility; hosts that need a machine-readable stage (to
     * colour a progress bar, build a stage timeline or translate the label) map
     * the text to this enum with HsBaStageFromText() and get a stable snake_case
     * identifier back with HsBaStageName(). A stage text that matches none of the
     * known pipeline stages maps to HSBA_STAGE_UNKNOWN, which is what a Lua-driven
     * custom pipeline reports for almost every tick.
     */
    typedef enum HsBaStage
    {
        HSBA_STAGE_UNKNOWN = 0,           ///< Unrecognised stage text (Lua-reported stages, custom scripts)
        HSBA_STAGE_LOAD_MODEL = 1,        ///< Model loading started
        HSBA_STAGE_MODEL_LOADED = 2,      ///< Model loaded, geometry validated
        HSBA_STAGE_SLICING = 3,           ///< Layer slicing started
        HSBA_STAGE_SLICING_LAYER = 4,     ///< Layer slicing in progress
        HSBA_STAGE_SLICE_DONE = 5,        ///< Layer slicing finished
        HSBA_STAGE_FLOOR = 6,             ///< Floor / raft generation started (SLA)
        HSBA_STAGE_FLOOR_DONE = 7,        ///< Floor / raft generation finished (SLA)
        HSBA_STAGE_SUPPORT = 8,           ///< Support generation started
        HSBA_STAGE_SUPPORT_DONE = 9,      ///< Support generation finished
        HSBA_STAGE_SUPPORT_DISABLED = 10, ///< Support stage skipped (disabled or spiral mode)
        HSBA_STAGE_FILL = 11,             ///< Infill started
        HSBA_STAGE_FILLING_LAYER = 12,    ///< Infill in progress
        HSBA_STAGE_FILL_DONE = 13,        ///< Infill finished
        HSBA_STAGE_PATH = 14,             ///< Tool-path / G-code generation started
        HSBA_STAGE_WRITE_FILE = 15,       ///< Writing the output artefact
        HSBA_STAGE_EXPORT = 16,           ///< Packaging / Lua export in progress
        HSBA_STAGE_DONE = 17,             ///< Pipeline finished
        HSBA_STAGE_CANCELLED = 18,        ///< Pipeline stopped because cancellation was requested
        HSBA_STAGE_ALIGN = 19,            ///< Scan/target registration started (post-processing)
        HSBA_STAGE_REMESH = 20,           ///< Point-cloud reconstruction into a mesh in progress
        HSBA_STAGE_STOCK = 21,            ///< Machining stock / coating allowance computation
        HSBA_STAGE_TOOLPATH = 22,         ///< Milling or spray tool-path generation in progress
        HSBA_STAGE_ZONE = 23,             ///< Coating zone partitioning in progress
        HSBA_STAGE_SPRAY = 24             ///< Spray/deposition path emission in progress
    } HsBaStage_t;

    /* ========================================================================
     *  FDM Types
     * ====================================================================== */

    /**
     * @brief FDM fill modes (C-compatible enum).
     */
    typedef enum HsBaFillMode
    {
        HSBA_FILL_LINE = 0,           ///< Parallel line fill
        HSBA_FILL_SIMPLE_ZIGZAG = 1,  ///< Simple zigzag fill
        HSBA_FILL_ZIGZAG = 2          ///< Advanced zigzag fill
    } HsBaFillMode_t;

    /**
     * @brief FDM support patterns (C-compatible enum).
     */
    typedef enum HsBaSupportPattern
    {
        HSBA_SUPPORT_PLANE = 0,     ///< Pillar support
        HSBA_SUPPORT_TREE = 1,      ///< Tree support
        HSBA_SUPPORT_HONEYCOMB = 2  ///< Honeycomb support
    } HsBaSupportPattern_t;

    /**
     * @brief GCode output firmware target (C-compatible enum).
     */
    typedef enum HsBaGCodeFirmware
    {
        HSBA_GCODE_MARLIN = 0,  ///< Marlin firmware (most common)
        HSBA_GCODE_REPRAP = 1,  ///< RepRap / RRF firmware
        HSBA_GCODE_KLIPPER = 2  ///< Klipper firmware
    } HsBaGCodeFirmware_t;

    /**
     * @brief FDM pipeline configuration (C-compatible struct).
     *
     * ABI guard: every Config starts with @c struct_size. Callers must either use
     * the matching HsBa*ConfigDefault() factory (which fills it with @c sizeof(cfg))
     * or set it explicitly. The library clones only @c min(struct_size, sizeof(new))
     * bytes and zero-fills the tail, so fields added later on the library side are
     * never read from a host compiled against an older header. A caller that leaves
     * @c struct_size at 0 (aggregate @c {0} initialization) is treated as
     * "size unknown" and receives the previous full-struct copy.
     */
    typedef struct HsBaFdmPipelineConfig
    {
        unsigned struct_size;  ///< Set to sizeof(HsBaFdmPipelineConfig_t); 0 = legacy full-size copy.

        /* Model Configuration */
        const char* model_name;  ///< Model name
        const char* model_path;  ///< Model file path

        /* Slice Configuration */
        float layer_height;        ///< Layer height (mm), default 0.2
        float first_layer_height;  ///< First layer height (mm), default 0.25

        /* Fill Configuration */
        double fill_spacing;       ///< Fill line spacing (mm), default 0.4
        HsBaFillMode_t fill_mode;  ///< Fill mode, default HSBA_FILL_ZIGZAG
        double fill_angle;         ///< Fill angle (degrees), default 45.0
        int wall_count;            ///< Wall perimeter count, default 3
        int top_layer_count;       ///< Top solid layer count, default 3
        int bottom_layer_count;    ///< Bottom solid layer count, default 3
        double infill_density;     ///< Infill density [0,1], default 0.2

        /* Support Configuration */
        int enable_support;                    ///< Enable support (0=false, 1=true), default 1
        float overhang_angle;                  ///< Overhang angle threshold (degrees), default 45.0
        float support_gap;                     ///< Gap between support and model (mm), default 0.5
        float support_diameter;                ///< Support column diameter (mm), default 2.0
        float support_density;                 ///< Support fill density [0,1], default 0.3
        HsBaSupportPattern_t support_pattern;  ///< Support pattern, default HSBA_SUPPORT_PLANE
        int interface_layers;                  ///< Interface layer count, default 2
        float interface_density;               ///< Interface layer density [0,1], default 0.5

        /* Path Configuration */
        float line_width;            ///< Line width (mm), default 0.4
        float print_speed;           ///< Print speed (mm/s), default 50.0
        float travel_speed;          ///< Travel speed (mm/s), default 100.0
        float extrusion_multiplier;  ///< Extrusion multiplier, default 1.0
        int spiral_mode;             ///< Spiralize outer wall into a single continuous rising path (vase mode)
                                     ///< (0=false, 1=true), default 0. When enabled, the outer wall is emitted as
                                     ///< one extrusion-continuous helix and per-layer infill/support are skipped.
        int randomize_start_point;   ///< Randomize the start point of closed contours/offset loops (0=false, 1=true),
                                     ///< default 0. Each loop starts at a per-layer deterministic random point on one
                                     ///< of its edges, staggering extrusion seams across layers and nested rings.

        /* GCode Output Configuration */
        HsBaGCodeFirmware_t gcode_firmware;  ///< Target firmware, default HSBA_GCODE_MARLIN
        float nozzle_diameter;               ///< Nozzle diameter (mm), default 0.4
        float filament_diameter;             ///< Filament diameter (mm), default 1.75
        float nozzle_temp;                   ///< Nozzle temperature (C), default 200.0
        float bed_temp;                      ///< Bed temperature (C), default 60.0
        float retract_length;                ///< Retraction length (mm), default 1.0
        float retract_speed;                 ///< Retraction speed (mm/s), default 40.0
        float first_layer_speed;             ///< First layer speed (mm/s), default 20.0

        /* Lua Custom Configuration */
        const char* support_lua_script;  ///< Support Lua script path (NULL to use built-in algorithm)
        const char* support_lua_func;    ///< Support Lua function name (NULL, default "generate_support")
        const char* infill_lua_script;   ///< Infill Lua script path (NULL to use built-in algorithm)
        const char* infill_lua_func;     ///< Infill Lua function name (NULL, default "generate_fill")

        /* Output Configuration */
        const char* output_path;  ///< Output G-code file path (can be NULL)

        /* GUI Support (appended last; keep at the struct tail so older hosts stay readable) */
        int capture_geometry;  ///< Store per-layer geometry for preview (0=false, 1=true), default 0
        const void* cancel_flag;  ///< Pointer to a std::atomic<bool> cancellation request (NULL = not
                                  ///< cancellable). The flag owner must outlive the pipeline run.
        int gcode_thumbnails;     ///< Embed model projection previews as G-code header comments (0=false, 1=true),
                                  ///< default 0. The blocks are written at the very top of the file.
        int gcode_thumbnail_size;  ///< Long edge of each preview in pixels, 0 = default 256, clamped to [32, 512]
    } HsBaFdmPipelineConfig_t;

    /**
     * @brief FDM pipeline result (C-compatible struct).
     *
     * Must call HsBaFreePipelineResult to release memory after use.
     */
    typedef struct HsBaFdmPipelineResult
    {
        int success;             ///< Success flag (0=false, 1=true)
        int total_layers;        ///< Total layer count
        char* gcode_content;     ///< G-code content (UTF-8, caller must free)
        char* error_message;     ///< Error message (UTF-8, caller must free)
        double elapsed_seconds;  ///< Elapsed time (seconds)
        long long geometry_id;   ///< Snapshot id for HsBaGetLayerGeometry (0 = none); release with
                                 ///< HsBaReleaseGeometrySnapshot. Valid only when capture_geometry was set.
    } HsBaFdmPipelineResult_t;

    /**
     * @brief Progress callback function type.
     * @param percent Progress percentage (0-100).
     * @param stage Current stage description (UTF-8 string).
     * @param user_data User-defined data pointer.
     */
    typedef void (*HsBaProgressCallback)(int percent, const char* stage, void* user_data);

    /**
     * @brief Result callback for async FDM pipeline.
     */
    typedef void (*HsBaResultCallback)(HsBaFdmPipelineResult_t result, void* user_data);

    /* ========================================================================
     *  SLA Types
     * ====================================================================== */

    /**
     * @brief SLA support patterns (C-compatible enum).
     */
    typedef enum HsBaSlaSupportPattern
    {
        HSBA_SLA_SUPPORT_SACRIFICIAL = 0,  ///< Sacrificial (thin column) support
        HSBA_SLA_SUPPORT_CONE = 1          ///< Cone-shaped support
    } HsBaSlaSupportPattern_t;

    /**
     * @brief SLA layer image format (C-compatible enum).
     */
    typedef enum HsBaSlaImageType
    {
        HSBA_SLA_IMAGE_PNG = 0,  ///< PNG (default, lossless)
        HSBA_SLA_IMAGE_JPG = 1,  ///< JPEG (lossy, smaller file size)
        HSBA_SLA_IMAGE_SVG = 2   ///< SVG (vector, scalable)
    } HsBaSlaImageType_t;

    /**
     * @brief SLA pipeline configuration (C-compatible struct).
     *
     * Covers model, slicing, floor/raft, support, export, and Lua customisation.
     */
    typedef struct HsBaSlaPipelineConfig
    {
        unsigned struct_size;  ///< See HsBaFdmPipelineConfig#struct_size.

        /* Model Configuration */
        const char* model_name;  ///< Model name
        const char* model_path;  ///< Model file path

        /* Slice Configuration */
        float layer_height;        ///< Layer height (mm), default 0.05
        float first_layer_height;  ///< First layer height (mm), default 0.1

        /* Exposure Configuration */
        float bottom_exposure_time;  ///< Bottom layer exposure (s), default 60.0
        float normal_exposure_time;  ///< Normal layer exposure (s), default 2.5
        float bottom_lift_distance;  ///< Bottom layer lift distance (mm), default 5.0
        float lift_distance;         ///< Normal lift distance (mm), default 3.0
        float lift_speed;            ///< Lift speed (mm/s), default 60.0
        float retract_speed;         ///< Retract speed (mm/s), default 150.0

        /* Floor / Raft Configuration */
        float floor_raft_offset;    ///< Raft outward offset from footprint (mm), default 2.0
        float floor_border_width;   ///< Floor border ring width (mm), default 1.0
        float floor_fill_spacing;   ///< Floor fill line spacing (mm), default 0.5
        float floor_fill_angle;     ///< Floor fill angle (degrees), default 0.0
        int floor_border_count;     ///< Number of floor border loops, default 2
        int floor_use_convex_hull;  ///< Use convex hull for floor (0=false, 1=true), default 0

        /* Support Configuration */
        int enable_support;                       ///< Enable support (0=false, 1=true), default 1
        float overhang_angle;                     ///< Overhang angle threshold (degrees), default 45.0
        float support_gap;                        ///< Gap between support and model (mm), default 0.5
        float support_diameter;                   ///< Support column diameter (mm), default 2.0
        float support_density;                    ///< Support fill density [0,1], default 0.3
        HsBaSlaSupportPattern_t support_pattern;  ///< Support pattern, default HSBA_SLA_SUPPORT_SACRIFICIAL

        /* Lua Custom Configuration */
        const char* support_lua_script;  ///< Support Lua script path (NULL = built-in)
        const char* support_lua_func;    ///< Support Lua function name (NULL = "generate_support")
        const char* floor_lua_script;    ///< Floor Lua script path (NULL = built-in)
        const char* floor_lua_func;      ///< Floor Lua function name (NULL = "generate_floor")
        const char* export_lua_script;   ///< Export Lua script path (NULL = built-in)
        const char* export_lua_func;     ///< Export Lua function name (NULL = "export_sla")

        /* Output Configuration */
        const char* output_path;        ///< Output zip file path (can be NULL)
        HsBaSlaImageType_t image_type;  ///< Layer image format, default HSBA_SLA_IMAGE_PNG
        int image_width;                ///< Image width in pixels (0 = auto), default 0
        int image_height;               ///< Image height in pixels (0 = auto), default 0

        /* GUI Support (appended last; see the FDM config note) */
        int capture_geometry;  ///< Store per-layer geometry for preview (0=false, 1=true), default 0
        const void* cancel_flag;  ///< Pointer to a std::atomic<bool> cancellation request (NULL = not cancellable)
    } HsBaSlaPipelineConfig_t;

    /**
     * @brief SLA pipeline result (C-compatible struct).
     *
     * Must call HsBaFreeSlaPipelineResult to release memory after use.
     */
    typedef struct HsBaSlaPipelineResult
    {
        int success;             ///< Success flag (0=false, 1=true)
        int total_layers;        ///< Total layer count
        char* export_path;       ///< Path to exported zip file (UTF-8, caller must free)
        char* error_message;     ///< Error message (UTF-8, caller must free)
        double elapsed_seconds;  ///< Elapsed time (seconds)
        long long geometry_id;   ///< Snapshot id for HsBaGetLayerGeometry (0 = none); release with
                                 ///< HsBaReleaseGeometrySnapshot
    } HsBaSlaPipelineResult_t;

    /**
     * @brief SLA progress callback function type.
     * @param percent Progress percentage (0-100).
     * @param stage Current stage description (UTF-8 string).
     * @param user_data User-defined data pointer.
     */
    typedef void (*HsBaSlaProgressCallback)(int percent, const char* stage, void* user_data);

    /**
     * @brief Result callback for async SLA pipeline.
     */
    typedef void (*HsBaSlaResultCallback)(HsBaSlaPipelineResult_t result, void* user_data);

    /* ========================================================================
     *  SLS Types
     * ====================================================================== */

    /**
     * @brief SLS pipeline configuration (C-compatible struct).
     *
     * SLS (Selective Laser Sintering) uses a powder bed process.
     * No floor/raft or support structures are needed; the powder bed
     * provides both support and thermal stability.
     * Output format is entirely determined by the Lua export script.
     */
    typedef struct HsBaSlsPipelineConfig
    {
        unsigned struct_size;  ///< See HsBaFdmPipelineConfig#struct_size.

        /* Model Configuration */
        const char* model_name;  ///< Model name
        const char* model_path;  ///< Model file path

        /* Slice Configuration */
        float layer_height;        ///< Layer height (mm), default 0.1
        float first_layer_height;  ///< First layer height (mm), default 0.15

        /* Laser Configuration */
        float laser_power;      ///< Laser power (W), default 30.0
        float scan_speed;       ///< Scan speed (mm/s), default 2000.0
        float hatch_spacing;    ///< Hatch line spacing (mm), default 0.15
        float hatch_rotation;   ///< Hatch rotation between layers (degrees), default 90.0
        float bed_temperature;  ///< Powder bed temperature (°C), default 180.0

        /* Lua Export Configuration (required - no standard output format) */
        const char* export_lua_script;  ///< Export Lua script path (must not be NULL)
        const char* export_lua_func;    ///< Export Lua function name (NULL = "export_sls")

        /* Output Configuration */
        const char* output_path;  ///< Output file path (can be NULL)

        /* GUI Support (appended last; see the FDM config note) */
        int capture_geometry;  ///< Store per-layer outlines for preview (0=false, 1=true), default 0
        const void* cancel_flag;  ///< Pointer to a std::atomic<bool> cancellation request (NULL = not cancellable)
    } HsBaSlsPipelineConfig_t;

    /**
     * @brief SLS pipeline result (C-compatible struct).
     *
     * Must call HsBaFreeSlsPipelineResult to release memory after use.
     */
    typedef struct HsBaSlsPipelineResult
    {
        int success;             ///< Success flag (0=false, 1=true)
        int total_layers;        ///< Total layer count
        char* export_path;       ///< Path to exported output file (UTF-8, caller must free)
        char* error_message;     ///< Error message (UTF-8, caller must free)
        double elapsed_seconds;  ///< Elapsed time (seconds)
        long long geometry_id;   ///< Snapshot id for HsBaGetLayerGeometry (0 = none); release with
                                 ///< HsBaReleaseGeometrySnapshot
    } HsBaSlsPipelineResult_t;

    /**
     * @brief SLS progress callback function type.
     * @param percent Progress percentage (0-100).
     * @param stage Current stage description (UTF-8 string).
     * @param user_data User-defined data pointer.
     */
    typedef void (*HsBaSlsProgressCallback)(int percent, const char* stage, void* user_data);

    /**
     * @brief Result callback for async SLS pipeline.
     */
    typedef void (*HsBaSlsResultCallback)(HsBaSlsPipelineResult_t result, void* user_data);

    /* ========================================================================
     *  SLM Types (metal powder-bed, laser/e-beam melting)
     *
     *  SLM mirrors the SLS process flow (Preprocess -> Slice -> Lua export).
     *  Metal-specific parameters (material, energy source, shielding gas) are
     *  folded into the config JSON handed to the export script.
     * ====================================================================== */

    /**
     * @brief SLM metal powder materials (C-compatible enum).
     */
    typedef enum HsBaSlmMaterial
    {
        HSBA_SLM_MATERIAL_IRON = 0,      ///< Iron-based powder
        HSBA_SLM_MATERIAL_ALUMINUM = 1,  ///< Aluminum-based powder
        HSBA_SLM_MATERIAL_TITANIUM = 2,  ///< Titanium-based powder
        HSBA_SLM_MATERIAL_UNKNOWN = 3    ///< Unspecified material
    } HsBaSlmMaterial_t;

    /**
     * @brief SLM energy source types (C-compatible enum).
     */
    typedef enum HsBaSlmLight
    {
        HSBA_SLM_LIGHT_LASER = 0,   ///< Laser melting
        HSBA_SLM_LIGHT_EBEAM = 1,   ///< Electron-beam melting
        HSBA_SLM_LIGHT_UNKNOWN = 2  ///< Unspecified energy source
    } HsBaSlmLight_t;

    /**
     * @brief Shared metal shielding-gas enum (used by SLM and WAAM).
     */
    typedef enum HsBaMetalProtectGas
    {
        HSBA_METAL_GAS_ARGON = 0,   ///< Argon shielding gas
        HSBA_METAL_GAS_HELIUM = 1,  ///< Helium shielding gas
        HSBA_METAL_GAS_N2 = 2,      ///< Nitrogen shielding gas
        HSBA_METAL_GAS_CO2 = 3,     ///< Carbon dioxide shielding gas
        HSBA_METAL_GAS_UNKNOWN = 4  ///< Unspecified gas
    } HsBaMetalProtectGas_t;

    /**
     * @brief SLM pipeline configuration (C-compatible struct).
     *
     * Mirrors the SLS flow (Preprocess -> Slice -> Lua export); metal-specific
     * parameters are handed to the export script via the config JSON.
     */
    typedef struct HsBaSlmPipelineConfig
    {
        unsigned struct_size;  ///< See HsBaFdmPipelineConfig#struct_size.

        const char* model_name;             ///< Model name
        const char* model_path;             ///< Model file path
        float layer_height;                 ///< Layer height (mm)
        float first_layer_height;           ///< First layer height (mm)
        float laser_power;                  ///< Energy source power (W)
        float scan_speed;                   ///< Scan speed (mm/s)
        float hatch_spacing;                ///< Hatch spacing (mm)
        float hatch_rotation;               ///< Hatch rotation angle (degrees)
        float bed_temperature;              ///< Build platform temperature (C)
        HsBaSlmMaterial_t material;         ///< Metal powder material
        HsBaSlmLight_t light_source;        ///< Energy source type
        HsBaMetalProtectGas_t protect_gas;  ///< Shielding gas
        const char* export_lua_script;      ///< Export Lua script path (required)
        const char* export_lua_func;        ///< Export Lua function name
        const char* output_path;            ///< Output file path (can be NULL)

        /* GUI Support (appended last; see the FDM config note) */
        int capture_geometry;   ///< Store per-layer outlines for preview (0=false, 1=true), default 0
        const void* cancel_flag;  ///< Pointer to a std::atomic<bool> cancellation request (NULL = not cancellable)
    } HsBaSlmPipelineConfig_t;

    /**
     * @brief SLM pipeline result (C-compatible struct).
     */
    typedef struct HsBaSlmPipelineResult
    {
        int success;             ///< Success flag (0=false, 1=true)
        int total_layers;        ///< Total layer count
        char* export_path;       ///< Path to exported result (UTF-8, caller must free)
        char* error_message;     ///< Error message (UTF-8, caller must free)
        double elapsed_seconds;  ///< Elapsed time (seconds)
        long long geometry_id;   ///< Snapshot id for HsBaGetLayerGeometry (0 = none); release with
                                 ///< HsBaReleaseGeometrySnapshot
    } HsBaSlmPipelineResult_t;

    /**
     * @brief Progress callback function type for the SLM pipeline.
     * @param percent Progress percentage (0-100).
     * @param stage Current stage description (UTF-8 string).
     * @param user_data User-defined data pointer.
     */
    typedef void (*HsBaSlmProgressCallback)(int percent, const char* stage, void* user_data);

    /**
     * @brief Result callback for async SLM pipeline.
     */
    typedef void (*HsBaSlmResultCallback)(HsBaSlmPipelineResult_t result, void* user_data);

    /* ========================================================================
     *  LOM Types (laminated object manufacturing, sheet bonding + cutting)
     * ====================================================================== */

    /**
     * @brief LOM sheet cutting modes (C-compatible enum).
     */
    typedef enum HsBaLomCutMode
    {
        HSBA_LOM_CUT_CONTOUR = 0,  ///< Contour cutting
        HSBA_LOM_CUT_HALFTONE = 1  ///< Halftone cutting
    } HsBaLomCutMode_t;

    /**
     * @brief LOM pipeline configuration (C-compatible struct).
     */
    typedef struct HsBaLomPipelineConfig
    {
        unsigned struct_size;  ///< See HsBaFdmPipelineConfig#struct_size.

        const char* model_name;         ///< Model name
        const char* model_path;         ///< Model file path
        float layer_height;             ///< Sheet thickness (mm)
        float first_layer_height;       ///< First sheet thickness (mm)
        float cut_speed;                ///< Laser cut speed (mm/s)
        float cut_margin;               ///< Contour offset (mm)
        float cut_power;                ///< Laser cut power [0,1]
        float bond_temperature;         ///< Bonding temperature (C)
        float bond_pressure;            ///< Bonding pressure (MPa)
        float bond_time;                ///< Bonding time per layer (s)
        int seal_contour;               ///< Seal part edge (0=false, 1=true)
        HsBaLomCutMode_t cut_mode;      ///< Sheet cutting mode
        const char* export_lua_script;  ///< Export Lua script path (required)
        const char* export_lua_func;    ///< Export Lua function name
        const char* output_path;        ///< Output file path (can be NULL)

        /* GUI Support (appended last; see the FDM config note) */
        int capture_geometry;   ///< Store per-layer outlines for preview (0=false, 1=true), default 0
        const void* cancel_flag;  ///< Pointer to a std::atomic<bool> cancellation request (NULL = not cancellable)
    } HsBaLomPipelineConfig_t;

    /**
     * @brief LOM pipeline result (C-compatible struct).
     */
    typedef struct HsBaLomPipelineResult
    {
        int success;             ///< Success flag (0=false, 1=true)
        int total_layers;        ///< Total layer count
        char* export_path;       ///< Path to exported result (UTF-8, caller must free)
        char* error_message;     ///< Error message (UTF-8, caller must free)
        double elapsed_seconds;  ///< Elapsed time (seconds)
        long long geometry_id;   ///< Snapshot id for HsBaGetLayerGeometry (0 = none); release with
                                 ///< HsBaReleaseGeometrySnapshot
    } HsBaLomPipelineResult_t;

    /**
     * @brief Progress callback function type for the LOM pipeline.
     * @param percent Progress percentage (0-100).
     * @param stage Current stage description (UTF-8 string).
     * @param user_data User-defined data pointer.
     */
    typedef void (*HsBaLomProgressCallback)(int percent, const char* stage, void* user_data);

    /**
     * @brief Result callback for async LOM pipeline.
     */
    typedef void (*HsBaLomResultCallback)(HsBaLomPipelineResult_t result, void* user_data);

    /* ========================================================================
     *  3DP Types (binder jetting, powder bed + liquid binder)
     * ====================================================================== */

    /**
     * @brief 3DP binder jetting modes (C-compatible enum).
     */
    typedef enum HsBaTdpBinderMode
    {
        HSBA_TDP_FULL_COLOR = 0,  ///< Full-color binder jetting
        HSBA_TDP_SINGLE = 1,      ///< Single-channel binder
        HSBA_TDP_SINTERING = 2    ///< Binder jetting followed by sintering
    } HsBaTdpBinderMode_t;

    /**
     * @brief 3DP pipeline configuration (C-compatible struct).
     */
    typedef struct HsBaTdpPipelineConfig
    {
        unsigned struct_size;  ///< See HsBaFdmPipelineConfig#struct_size.

        const char* model_name;           ///< Model name
        const char* model_path;           ///< Model file path
        float layer_height;               ///< Layer height (mm)
        float first_layer_height;         ///< First layer height (mm)
        int head_count;                   ///< Print head nozzle count
        float drop_spacing;               ///< Binder drop spacing (mm)
        float binder_saturation;          ///< Binder saturation [0,1]
        float ink_curing_time;            ///< Per-layer curing time (s)
        float bed_temperature;            ///< Powder bed temperature (C)
        HsBaTdpBinderMode_t binder_mode;  ///< Binder jetting mode
        const char* export_lua_script;    ///< Export Lua script path (required)
        const char* export_lua_func;      ///< Export Lua function name
        const char* output_path;          ///< Output file path (can be NULL)
        int spiral_mode;  ///< Spiralize outer contour into a continuous rising path (0=false, 1=true), default 0
        int randomize_start_point;  ///< Randomize closed contour start points on edge interiors per layer (0=false,
                                    ///< 1=true), default 0

        /* GUI Support (appended last; see the FDM config note) */
        int capture_geometry;   ///< Store per-layer outlines for preview (0=false, 1=true), default 0
        const void* cancel_flag;  ///< Pointer to a std::atomic<bool> cancellation request (NULL = not cancellable)
    } HsBaTdpPipelineConfig_t;

    /**
     * @brief 3DP pipeline result (C-compatible struct).
     */
    typedef struct HsBaTdpPipelineResult
    {
        int success;             ///< Success flag (0=false, 1=true)
        int total_layers;        ///< Total layer count
        char* export_path;       ///< Path to exported result (UTF-8, caller must free)
        char* error_message;     ///< Error message (UTF-8, caller must free)
        double elapsed_seconds;  ///< Elapsed time (seconds)
        long long geometry_id;   ///< Snapshot id for HsBaGetLayerGeometry (0 = none); release with
                                 ///< HsBaReleaseGeometrySnapshot
    } HsBaTdpPipelineResult_t;

    /**
     * @brief Progress callback function type for the 3DP pipeline.
     * @param percent Progress percentage (0-100).
     * @param stage Current stage description (UTF-8 string).
     * @param user_data User-defined data pointer.
     */
    typedef void (*HsBaTdpProgressCallback)(int percent, const char* stage, void* user_data);

    /**
     * @brief Result callback for async 3DP pipeline.
     */
    typedef void (*HsBaTdpResultCallback)(HsBaTdpPipelineResult_t result, void* user_data);

    /* ========================================================================
     *  WAAM Types (wire arc additive manufacturing, robot deposition)
     *
     *  WAAM differs fundamentally from the bed-based modes: its output is a
     *  robot language program (ABB/KUKA/FANUC) rather than a layer zip.
     * ====================================================================== */

    /**
     * @brief WAAM feedstock wire materials (C-compatible enum).
     */
    typedef enum HsBaWaamMaterial
    {
        HSBA_WAAM_MATERIAL_STEEL = 0,     ///< Steel wire
        HSBA_WAAM_MATERIAL_ALUMINUM = 1,  ///< Aluminum wire
        HSBA_WAAM_MATERIAL_TITANIUM = 2,  ///< Titanium wire
        HSBA_WAAM_MATERIAL_COPPER = 3,    ///< Copper wire
        HSBA_WAAM_MATERIAL_UNKNOWN = 4    ///< Unspecified material
    } HsBaWaamMaterial_t;

    /**
     * @brief WAAM welding process types (C-compatible enum).
     */
    typedef enum HsBaWaamWeldProcess
    {
        HSBA_WAAM_WELD_ARC = 0,     ///< Arc welding
        HSBA_WAAM_WELD_LASER = 1,   ///< Laser welding
        HSBA_WAAM_WELD_UNKNOWN = 2  ///< Unspecified process
    } HsBaWaamWeldProcess_t;

    /**
     * @brief WAAM protection methods (C-compatible enum).
     */
    typedef enum HsBaWaamProtection
    {
        HSBA_WAAM_PROTECTION_SHIELD_GAS = 0,  ///< Shielding-gas protection
        HSBA_WAAM_PROTECTION_VACUUM = 1,      ///< Vacuum protection
        HSBA_WAAM_PROTECTION_UNKNOWN = 2      ///< Unspecified protection
    } HsBaWaamProtection_t;

    /**
     * @brief WAAM target robot controller types (C-compatible enum).
     */
    typedef enum HsBaWaamRobotType
    {
        HSBA_WAAM_ROBOT_ABB = 0,     ///< ABB robot language
        HSBA_WAAM_ROBOT_KUKA = 1,    ///< KUKA robot language
        HSBA_WAAM_ROBOT_FANUC = 2,   ///< FANUC robot language
        HSBA_WAAM_ROBOT_UNKNOWN = 3  ///< Requires a Lua path script
    } HsBaWaamRobotType_t;

    /**
     * @brief WAAM pipeline configuration (C-compatible struct).
     *
     * Output is a robot language program rather than a layer zip.
     */
    typedef struct HsBaWaamPipelineConfig
    {
        unsigned struct_size;  ///< See HsBaFdmPipelineConfig#struct_size.

        const char* model_name;                 ///< Model name
        const char* model_path;                 ///< Model file path
        float layer_height;                     ///< Bead/layer height (mm)
        float first_layer_height;               ///< First layer height (mm)
        float bead_width;                       ///< Deposited bead width (mm)
        float travel_speed;                     ///< Torch travel speed (mm/s)
        float wire_feed_speed;                  ///< Wire feed speed (m/min)
        float arc_current;                      ///< Welding current (A)
        float arc_voltage;                      ///< Arc voltage (V)
        float gas_flow_rate;                    ///< Shielding gas flow (L/min)
        HsBaWaamMaterial_t material;            ///< Feedstock wire material
        HsBaWaamWeldProcess_t welding_process;  ///< Welding process type
        HsBaWaamProtection_t protection;        ///< Protection method
        HsBaMetalProtectGas_t protect_gas;      ///< Shielding gas
        float interpass_temperature;            ///< Interpass temperature (C)
        HsBaWaamRobotType_t robot_type;         ///< Target robot controller
        const char* path_lua_script;            ///< Optional custom robot-code generator
        const char* path_lua_func;              ///< Optional Lua function name
        const char* output_path;                ///< Output file path (can be NULL)
        int spiral_mode;  ///< Deposit the outer wall as one continuous, Z-rising bead (0=false, 1=true), default 0
        int randomize_start_point;  ///< Randomize closed contour start points on edge interiors per layer (0=false,
                                    ///< 1=true), default 0

        /* GUI Support (appended last; see the FDM config note) */
        int capture_geometry;   ///< Store per-layer outlines for preview (0=false, 1=true), default 0
        const void* cancel_flag;  ///< Pointer to a std::atomic<bool> cancellation request (NULL = not cancellable)
    } HsBaWaamPipelineConfig_t;

    /**
     * @brief WAAM pipeline result (C-compatible struct).
     */
    typedef struct HsBaWaamPipelineResult
    {
        int success;             ///< Success flag (0=false, 1=true)
        int total_layers;        ///< Total layer count
        char* output_path;       ///< Path to the generated robot program (UTF-8, caller must free)
        char* error_message;     ///< Error message (UTF-8, caller must free)
        double elapsed_seconds;  ///< Elapsed time (seconds)
        long long geometry_id;   ///< Snapshot id for HsBaGetLayerGeometry (0 = none); release with
                                 ///< HsBaReleaseGeometrySnapshot
    } HsBaWaamPipelineResult_t;

    /**
     * @brief Progress callback function type for the WAAM pipeline.
     * @param percent Progress percentage (0-100).
     * @param stage Current stage description (UTF-8 string).
     * @param user_data User-defined data pointer.
     */
    typedef void (*HsBaWaamProgressCallback)(int percent, const char* stage, void* user_data);

    /**
     * @brief Result callback for async WAAM pipeline.
     */
    typedef void (*HsBaWaamResultCallback)(HsBaWaamPipelineResult_t result, void* user_data);

    /* ========================================================================
     *  File Transfer Types
     * ====================================================================== */

    /**
     * @brief File transfer pipeline configuration (C-compatible struct).
     *
     * Uses RemoteExecutorConnectionPool to send files to a remote service.
     */
    typedef struct HsBaFileTransferPipelineConfig
    {
        unsigned struct_size;  ///< See HsBaFdmPipelineConfig#struct_size.

        /* Connection Configuration */
        const char* host;  ///< Remote host address (must not be NULL)
        const char* port;  ///< Remote service port (must not be NULL)
        int pool_size;     ///< Connection pool size [1,16], default 4

        /* File Configuration */
        const char** file_paths;  ///< Array of file paths to transfer (must not be NULL)
        int file_count;           ///< Number of files in file_paths array

        /* GUI Support (appended last; capture_geometry is unused by this pipeline) */
        int capture_geometry;   ///< Ignored, kept for struct uniformity, default 0
        const void* cancel_flag;  ///< Pointer to a std::atomic<bool> cancellation request (NULL = not cancellable)
    } HsBaFileTransferPipelineConfig_t;

    /**
     * @brief File transfer pipeline result (C-compatible struct).
     *
     * Must call HsBaFreeFileTransferPipelineResult to release memory after use.
     */
    typedef struct HsBaFileTransferPipelineResult
    {
        int success;             ///< Success flag (0=false, 1=true)
        int files_transferred;   ///< Number of files successfully transferred
        int total_files;         ///< Total number of files requested
        char* error_message;     ///< Error message (UTF-8, caller must free)
        double elapsed_seconds;  ///< Elapsed time (seconds)
        long long geometry_id;   ///< Always 0: this pipeline produces no layer geometry
    } HsBaFileTransferPipelineResult_t;

    /**
     * @brief File transfer progress callback function type.
     * @param percent Progress percentage (0-100).
     * @param stage Current stage description (UTF-8 string).
     * @param user_data User-defined data pointer.
     */
    typedef void (*HsBaFileTransferProgressCallback)(int percent, const char* stage, void* user_data);

    /**
     * @brief Result callback for async file transfer pipeline.
     */
    typedef void (*HsBaFileTransferResultCallback)(HsBaFileTransferPipelineResult_t result, void* user_data);

    /* ========================================================================
     *  Custom Lua Pipeline Types
     * ====================================================================== */

    /**
     * @brief Fully Lua-driven custom pipeline configuration (C-compatible struct).
     *
     * Unlike the FDM/SLA/SLS pipelines, the entire workflow (stage order and
     * content) is defined by the Lua entry function inside `pipeline_lua_script`
     * (or `pipeline_lua_source`). The C++ side only exposes the pipeline
     * building blocks (model loading, slicing, support, fill, floor, G-code
     * path output, SLA/SLS packaging) through the global `HsBa` Lua table.
     */
    typedef struct HsBaCustomPipelineConfig
    {
        unsigned struct_size;  ///< See HsBaFdmPipelineConfig#struct_size.

        /* Lua Pipeline Definition */
        const char* pipeline_lua_script;  ///< Path to the pipeline Lua script (must not be NULL unless source is set)
        const char* pipeline_lua_source;  ///< Inline Lua source executed before the script file (can be NULL)
        const char* entry_func;           ///< Lua entry function name (NULL = "run_pipeline")
        const char* config_json;          ///< Free-form JSON string passed to Lua as `pipeline_config` (can be NULL)

        /* Model Configuration (optional, passed to Lua as `model_name` / `model_path`) */
        const char* model_name;  ///< Model name (can be NULL)
        const char* model_path;  ///< Model file path (can be NULL)

        /* Output Configuration */
        const char* output_path;  ///< Default output path passed to Lua as `output_path` (can be NULL)

        /* GUI Support (appended last; capture_geometry is unused because the layer data
         * lives inside the Lua script, and HsBaStage mapping is best-effort here) */
        int capture_geometry;   ///< Ignored, kept for struct uniformity, default 0
        const void* cancel_flag;  ///< Pointer to a std::atomic<bool> cancellation request (NULL = not cancellable)
    } HsBaCustomPipelineConfig_t;

    /**
     * @brief Custom Lua pipeline result (C-compatible struct).
     *
     * Must call HsBaFreeCustomPipelineResult to release memory after use.
     */
    typedef struct HsBaCustomPipelineResult
    {
        int success;             ///< Success flag (0=false, 1=true)
        int total_layers;        ///< Layer count reported by the Lua script (0 if not set)
        char* output_path;       ///< Output path reported by the Lua script (caller must free)
        char* result_string;     ///< String returned by the Lua entry function (caller must free)
        char* error_message;     ///< Error message (UTF-8, caller must free)
        double elapsed_seconds;  ///< Elapsed time (seconds)
        long long geometry_id;   ///< Always 0: layer data of a Lua-driven pipeline stays inside the script
    } HsBaCustomPipelineResult_t;

    /**
     * @brief Custom Lua pipeline progress callback function type.
     * @param percent Progress percentage (0-100, chosen by the Lua script).
     * @param stage Current stage description (UTF-8 string).
     * @param user_data User-defined data pointer.
     */
    typedef void (*HsBaCustomProgressCallback)(int percent, const char* stage, void* user_data);

    /**
     * @brief Result callback for async custom Lua pipeline.
     */
    typedef void (*HsBaCustomResultCallback)(HsBaCustomPipelineResult_t result, void* user_data);

    /* ========================================================================
     *  Post-Processing Types (subtractive machining / coating of a printed part)
     * ====================================================================== */

    /**
     * @brief Subtractive post-processing path strategies (C-compatible enum).
     */
    typedef enum HsBaMachineStrategy
    {
        HSBA_MACHINE_RING = 0,    ///< Concentric ring clearing (inward offsets of the layer contour)
        HSBA_MACHINE_ZIGZAG = 1   ///< Zigzag pass clearing within the stock region
    } HsBaMachineStrategy_t;

    /**
     * @brief Subtractive post-processing layering axis (C-compatible enum).
     */
    typedef enum HsBaMachineAxis
    {
        HSBA_MACHINE_AXIS_Z = 0,  ///< Slice perpendicular to Z (default build orientation)
        HSBA_MACHINE_AXIS_X = 1,  ///< Slice perpendicular to X
        HSBA_MACHINE_AXIS_Y = 2   ///< Slice perpendicular to Y
    } HsBaMachineAxis_t;

    /**
     * @brief Coating post-processing modes (C-compatible enum).
     */
    typedef enum HsBaCoatingMode
    {
        HSBA_COAT_PAINT = 0,         ///< Paint / spray coating along the part surface
        HSBA_COAT_PLATING = 1,       ///< Plating: the coat grows as a uniform shell offset
        HSBA_COAT_INKJET_MASK = 2    ///< Inkjet colouring: per-layer zone masks, no geometry change
    } HsBaCoatingMode_t;

    /**
     * @brief Subtractive (cut/Grind) post-processing pipeline configuration.
     *
     * The part is scanned after printing; the measured point cloud is rebuilt into a
     * mesh, differenced against the target model to obtain the stock that must be
     * removed, and the result is machined layer by layer. Both models may be supplied
     * either as pool names (already loaded and published through HsBaPublishModel) or
     * as file paths, which the pipeline loads on demand.
     */
    typedef struct HsBaMachinePipelineConfig
    {
        unsigned struct_size;  ///< See HsBaFdmPipelineConfig#struct_size.

        /* Target Geometry */
        const char* model_name;  ///< Final-part model pool name (wins over model_path, can be NULL)
        const char* model_path;  ///< Final-part model file path (also the REST multipart binding field)

        /* Scanned Geometry */
        const char* scan_name;  ///< Measured point-cloud pool name (can be NULL)
        const char* scan_path;  ///< Measured point-cloud file path, XYZ/VDB/PLY (can be NULL)

        /* Machining Parameters */
        float stock_allowance;    ///< Surface material left untouched after machining (mm)
        float layer_height;       ///< Depth of cut per machining level (mm)
        float cutter_diameter;    ///< Cutter/grinding tool diameter (mm)
        float stepover;           ///< Radial distance between neighbouring passes (mm)
        HsBaMachineStrategy_t strategy;  ///< In-layer removal strategy
        HsBaMachineAxis_t axis;          ///< Leveling axis of the machining layers

        /* Point-Cloud Preparation */
        float voxel_size;   ///< Reconstruction/downsampling voxel edge (mm), 0 = estimate from bounds
        int outlier_k;      ///< Statistical outlier neighbour count, 0 = keep every point

        /* Output Configuration */
        const char* output_path;             ///< Tool-path file (.nc/.gcode), NULL = derived from the model name
        const char* post_process_lua_script; ///< Inline Lua text injecting CAM words (M3/M6/G43, ...); NULL = raw G-code

        /* GUI Support (appended last; see the FDM config note) */
        int capture_geometry;    ///< Store per-level outlines for preview (0=false, 1=true), default 0
        const void* cancel_flag; ///< Pointer to a std::atomic<bool> cancellation request (NULL = not cancellable)
    } HsBaMachinePipelineConfig_t;

    /**
     * @brief Subtractive post-processing pipeline result (C-compatible struct).
     *
     * Must call HsBaFreeMachinePipelineResult to release memory after use.
     */
    typedef struct HsBaMachinePipelineResult
    {
        int success;             ///< Success flag (0=false, 1=true)
        int total_layers;        ///< Number of machining levels generated
        char* output_path;       ///< Path of the written tool path (UTF-8, caller must free)
        char* error_message;     ///< Error message (UTF-8, caller must free)
        double elapsed_seconds;  ///< Elapsed time (seconds)
        int scan_point_count;    ///< Points that took part in the reconstruction after filtering
        float removed_volume;    ///< Planned removal volume (mm^3), 0 when nothing was computed
        long long geometry_id;   ///< Snapshot id for HsBaGetLayerGeometry (0 = none)
    } HsBaMachinePipelineResult_t;

    /**
     * @brief Machine progress callback function type.
     * @param percent Progress percentage (0-100).
     * @param stage Current stage description (UTF-8 string).
     * @param user_data User-defined data pointer.
     */
    typedef void (*HsBaMachineProgressCallback)(int percent, const char* stage, void* user_data);

    /**
     * @brief Result callback for async machine pipeline.
     *
     * The struct is a borrowed snapshot owned by the job, which releases it and its malloc-held
     * strings when the callback returns; the callback must not call HsBaFreeMachinePipelineResult.
     */
    typedef void (*HsBaMachineResultCallback)(HsBaMachinePipelineResult_t result, void* user_data);

    /**
     * @brief Coating (paint/plating) post-processing pipeline configuration.
     *
     * No material is removed: the part geometry only grows by the coat thickness
     * (plating) or stays untouched (paint, inkjet). The output is a robot program for
     * the spray gun plus, optionally, per-layer zone masks used by an inkjet head.
     */
    typedef struct HsBaCoatingPipelineConfig
    {
        unsigned struct_size;  ///< See HsBaFdmPipelineConfig#struct_size.

        /* Part Geometry */
        const char* model_name;  ///< Part model pool name (wins over model_path, can be NULL)
        const char* model_path;  ///< Part model file path (also the REST multipart binding field)

        /* Coating Parameters */
        HsBaCoatingMode_t mode;  ///< Coating technique
        float coat_thickness;    ///< Nominal coat thickness (mm), drives the plating shell offset
        const char* zones_json;  ///< Zone table [{"name":..,"offset":..,"z_from":..,"z_to":..,"color":..,"tolerance":..}], NULL = one zone
        const char* color_source_path;  ///< Coloured source mesh (.obj+.mtl or .ply) for zones that carry "color", NULL = zones are geometric only

        /* Spray Path Parameters */
        float spray_pitch;      ///< Distance between neighbouring gun passes (mm)
        float spray_standoff;   ///< Nozzle distance from the surface (mm), added to the path offset
        HsBaMachineAxis_t spray_axis;   ///< Approach axis of the gun paths (leveling axis of the coat layers)
        int samples_per_turn;   ///< Surface-helix samples per revolution (>=3)
        const char* robot_brand; ///< Target controller language: "ABB"/"KUKA"/"FANUC", NULL = ABB

        /* Output Configuration */
        const char* output_path;        ///< Robot program path, NULL = derived from the model name
        int export_mask_images;         ///< Emit per-layer zone masks next to the program (0=false, 1=true)
        const char* export_lua_script;  ///< Optional Lua export override (see the SLA/SLS export contract)

        /* GUI Support (appended last; see the FDM config note) */
        int capture_geometry;    ///< Store per-layer zone outlines for preview (0=false, 1=true), default 0
        const void* cancel_flag; ///< Pointer to a std::atomic<bool> cancellation request (NULL = not cancellable)
    } HsBaCoatingPipelineConfig_t;

    /**
     * @brief Coating post-processing pipeline result (C-compatible struct).
     *
     * Must call HsBaFreeCoatingPipelineResult to release memory after use.
     */
    typedef struct HsBaCoatingPipelineResult
    {
        int success;             ///< Success flag (0=false, 1=true)
        int total_layers;        ///< Number of coating levels generated
        char* output_path;       ///< Path of the written robot program (UTF-8, caller must free)
        char* error_message;     ///< Error message (UTF-8, caller must free)
        double elapsed_seconds;  ///< Elapsed time (seconds)
        int zone_count;          ///< Zones the coating was partitioned into
        float coat_volume;       ///< Coat volume budget (mm^3)
        char* mask_dir;          ///< Directory holding the per-layer mask files (NULL when not exported)
        long long geometry_id;   ///< Snapshot id for HsBaGetLayerGeometry (0 = none)
        int color_channel_count; ///< Ink channels filled by coloured zones (0 = none), appended last
    } HsBaCoatingPipelineResult_t;

    /**
     * @brief Coating progress callback function type.
     * @param percent Progress percentage (0-100).
     * @param stage Current stage description (UTF-8 string).
     * @param user_data User-defined data pointer.
     */
    typedef void (*HsBaCoatingProgressCallback)(int percent, const char* stage, void* user_data);

    /**
     * @brief Result callback for async coating pipeline.
     *
     * The struct is a borrowed snapshot owned by the job, which releases it and its malloc-held
     * strings when the callback returns; the callback must not call HsBaFreeCoatingPipelineResult.
     */
    typedef void (*HsBaCoatingResultCallback)(HsBaCoatingPipelineResult_t result, void* user_data);

    /* ========================================================================
     *  Default config initializers (inline, no DLL dependency)
     * ====================================================================== */

    /**
     * @brief Initialize FDM pipeline config with default values.
     * @return Default configuration struct (string fields are NULL).
     */
    static inline HsBaFdmPipelineConfig_t HsBaFdmConfigDefault(void)
    {
        HsBaFdmPipelineConfig_t cfg;
        cfg.struct_size = sizeof(cfg);
        cfg.model_name = 0;
        cfg.model_path = 0;
        cfg.layer_height = 0.2f;
        cfg.first_layer_height = 0.25f;
        cfg.fill_spacing = 0.4;
        cfg.fill_mode = HSBA_FILL_ZIGZAG;
        cfg.fill_angle = 45.0;
        cfg.wall_count = 3;
        cfg.top_layer_count = 3;
        cfg.bottom_layer_count = 3;
        cfg.infill_density = 0.2;
        cfg.enable_support = 1;
        cfg.overhang_angle = 45.0f;
        cfg.support_gap = 0.5f;
        cfg.support_diameter = 2.0f;
        cfg.support_density = 0.3f;
        cfg.support_pattern = HSBA_SUPPORT_PLANE;
        cfg.interface_layers = 2;
        cfg.interface_density = 0.5f;
        cfg.line_width = 0.4f;
        cfg.print_speed = 50.0f;
        cfg.travel_speed = 100.0f;
        cfg.extrusion_multiplier = 1.0f;
        cfg.spiral_mode = 0;
        cfg.randomize_start_point = 0;
        cfg.gcode_firmware = HSBA_GCODE_MARLIN;
        cfg.nozzle_diameter = 0.4f;
        cfg.filament_diameter = 1.75f;
        cfg.nozzle_temp = 200.0f;
        cfg.bed_temp = 60.0f;
        cfg.retract_length = 1.0f;
        cfg.retract_speed = 40.0f;
        cfg.first_layer_speed = 20.0f;
        cfg.support_lua_script = 0;
        cfg.support_lua_func = 0;
        cfg.infill_lua_script = 0;
        cfg.infill_lua_func = 0;
        cfg.output_path = 0;
        cfg.capture_geometry = 0;
        cfg.cancel_flag = 0;
        cfg.gcode_thumbnails = 0;
        cfg.gcode_thumbnail_size = 0;
        return cfg;
    }

    /**
     * @brief Initialize SLA pipeline config with default values.
     * @return Default configuration struct (string fields are NULL).
     */
    static inline HsBaSlaPipelineConfig_t HsBaSlaConfigDefault(void)
    {
        HsBaSlaPipelineConfig_t cfg;
        cfg.struct_size = sizeof(cfg);
        cfg.model_name = 0;
        cfg.model_path = 0;
        cfg.layer_height = 0.05f;
        cfg.first_layer_height = 0.1f;
        cfg.bottom_exposure_time = 60.0f;
        cfg.normal_exposure_time = 2.5f;
        cfg.bottom_lift_distance = 5.0f;
        cfg.lift_distance = 3.0f;
        cfg.lift_speed = 60.0f;
        cfg.retract_speed = 150.0f;
        cfg.floor_raft_offset = 2.0f;
        cfg.floor_border_width = 1.0f;
        cfg.floor_fill_spacing = 0.5f;
        cfg.floor_fill_angle = 0.0f;
        cfg.floor_border_count = 2;
        cfg.floor_use_convex_hull = 0;
        cfg.enable_support = 1;
        cfg.overhang_angle = 45.0f;
        cfg.support_gap = 0.5f;
        cfg.support_diameter = 2.0f;
        cfg.support_density = 0.3f;
        cfg.support_pattern = HSBA_SLA_SUPPORT_SACRIFICIAL;
        cfg.support_lua_script = 0;
        cfg.support_lua_func = 0;
        cfg.floor_lua_script = 0;
        cfg.floor_lua_func = 0;
        cfg.export_lua_script = 0;
        cfg.export_lua_func = 0;
        cfg.output_path = 0;
        cfg.image_type = HSBA_SLA_IMAGE_PNG;
        cfg.image_width = 0;
        cfg.image_height = 0;
        cfg.capture_geometry = 0;
        cfg.cancel_flag = 0;
        return cfg;
    }

    /**
     * @brief Initialize SLS pipeline config with default values.
     * @return Default configuration struct (string fields are NULL).
     */
    static inline HsBaSlsPipelineConfig_t HsBaSlsConfigDefault(void)
    {
        HsBaSlsPipelineConfig_t cfg;
        cfg.struct_size = sizeof(cfg);
        cfg.model_name = 0;
        cfg.model_path = 0;
        cfg.layer_height = 0.1f;
        cfg.first_layer_height = 0.15f;
        cfg.laser_power = 30.0f;
        cfg.scan_speed = 2000.0f;
        cfg.hatch_spacing = 0.15f;
        cfg.hatch_rotation = 90.0f;
        cfg.bed_temperature = 180.0f;
        cfg.export_lua_script = 0;
        cfg.export_lua_func = 0;
        cfg.output_path = 0;
        cfg.capture_geometry = 0;
        cfg.cancel_flag = 0;
        return cfg;
    }

    /**
     * @brief Initialize SLM pipeline config with default values.
     * @return Default configuration struct (string fields are NULL).
     */
    static inline HsBaSlmPipelineConfig_t HsBaSlmConfigDefault(void)
    {
        HsBaSlmPipelineConfig_t cfg;
        cfg.struct_size = sizeof(cfg);
        cfg.model_name = 0;
        cfg.model_path = 0;
        cfg.layer_height = 0.06f;
        cfg.first_layer_height = 0.08f;
        cfg.laser_power = 200.0f;
        cfg.scan_speed = 1000.0f;
        cfg.hatch_spacing = 0.1f;
        cfg.hatch_rotation = 67.0f;
        cfg.bed_temperature = 100.0f;
        cfg.material = HSBA_SLM_MATERIAL_TITANIUM;
        cfg.light_source = HSBA_SLM_LIGHT_LASER;
        cfg.protect_gas = HSBA_METAL_GAS_ARGON;
        cfg.export_lua_script = 0;
        cfg.export_lua_func = 0;
        cfg.output_path = 0;
        cfg.capture_geometry = 0;
        cfg.cancel_flag = 0;
        return cfg;
    }

    /**
     * @brief Initialize LOM pipeline config with default values.
     * @return Default configuration struct (string fields are NULL).
     */
    static inline HsBaLomPipelineConfig_t HsBaLomConfigDefault(void)
    {
        HsBaLomPipelineConfig_t cfg;
        cfg.struct_size = sizeof(cfg);
        cfg.model_name = 0;
        cfg.model_path = 0;
        cfg.layer_height = 0.2f;
        cfg.first_layer_height = 0.2f;
        cfg.cut_speed = 300.0f;
        cfg.cut_margin = 0.5f;
        cfg.cut_power = 0.8f;
        cfg.bond_temperature = 150.0f;
        cfg.bond_pressure = 1.0f;
        cfg.bond_time = 5.0f;
        cfg.seal_contour = 1;
        cfg.cut_mode = HSBA_LOM_CUT_CONTOUR;
        cfg.export_lua_script = 0;
        cfg.export_lua_func = 0;
        cfg.output_path = 0;
        cfg.capture_geometry = 0;
        cfg.cancel_flag = 0;
        return cfg;
    }

    /**
     * @brief Initialize 3DP pipeline config with default values.
     * @return Default configuration struct (string fields are NULL).
     */
    static inline HsBaTdpPipelineConfig_t HsBaTdpConfigDefault(void)
    {
        HsBaTdpPipelineConfig_t cfg;
        cfg.struct_size = sizeof(cfg);
        cfg.model_name = 0;
        cfg.model_path = 0;
        cfg.layer_height = 0.1f;
        cfg.first_layer_height = 0.12f;
        cfg.head_count = 128;
        cfg.drop_spacing = 0.05f;
        cfg.binder_saturation = 0.6f;
        cfg.ink_curing_time = 1.0f;
        cfg.bed_temperature = 40.0f;
        cfg.binder_mode = HSBA_TDP_SINGLE;
        cfg.export_lua_script = 0;
        cfg.export_lua_func = 0;
        cfg.output_path = 0;
        cfg.spiral_mode = 0;
        cfg.randomize_start_point = 0;
        cfg.capture_geometry = 0;
        cfg.cancel_flag = 0;
        return cfg;
    }

    /**
     * @brief Initialize WAAM pipeline config with default values.
     * @return Default configuration struct (string fields are NULL).
     */
    static inline HsBaWaamPipelineConfig_t HsBaWaamConfigDefault(void)
    {
        HsBaWaamPipelineConfig_t cfg;
        cfg.struct_size = sizeof(cfg);
        cfg.model_name = 0;
        cfg.model_path = 0;
        cfg.layer_height = 0.8f;
        cfg.first_layer_height = 1.0f;
        cfg.bead_width = 1.2f;
        cfg.travel_speed = 8.0f;
        cfg.wire_feed_speed = 5.0f;
        cfg.arc_current = 180.0f;
        cfg.arc_voltage = 22.0f;
        cfg.gas_flow_rate = 15.0f;
        cfg.material = HSBA_WAAM_MATERIAL_STEEL;
        cfg.welding_process = HSBA_WAAM_WELD_ARC;
        cfg.protection = HSBA_WAAM_PROTECTION_SHIELD_GAS;
        cfg.protect_gas = HSBA_METAL_GAS_ARGON;
        cfg.interpass_temperature = 100.0f;
        cfg.robot_type = HSBA_WAAM_ROBOT_ABB;
        cfg.path_lua_script = 0;
        cfg.path_lua_func = 0;
        cfg.output_path = 0;
        cfg.spiral_mode = 0;
        cfg.randomize_start_point = 0;
        cfg.capture_geometry = 0;
        cfg.cancel_flag = 0;
        return cfg;
    }

    /**
     * @brief Initialize file transfer pipeline config with default values.
     * @return Default configuration struct (string fields are NULL).
     */
    static inline HsBaFileTransferPipelineConfig_t HsBaFileTransferConfigDefault(void)
    {
        HsBaFileTransferPipelineConfig_t cfg;
        cfg.struct_size = sizeof(cfg);
        cfg.host = 0;
        cfg.port = 0;
        cfg.pool_size = 4;
        cfg.file_paths = 0;
        cfg.file_count = 0;
        cfg.capture_geometry = 0;
        cfg.cancel_flag = 0;
        return cfg;
    }

    /**
     * @brief Initialize custom Lua pipeline config with default values.
     * @return Default configuration struct (string fields are NULL).
     */
    static inline HsBaCustomPipelineConfig_t HsBaCustomConfigDefault(void)
    {
        HsBaCustomPipelineConfig_t cfg;
        cfg.struct_size = sizeof(cfg);
        cfg.pipeline_lua_script = 0;
        cfg.pipeline_lua_source = 0;
        cfg.entry_func = 0;
        cfg.config_json = 0;
        cfg.model_name = 0;
        cfg.model_path = 0;
        cfg.output_path = 0;
        cfg.capture_geometry = 0;
        cfg.cancel_flag = 0;
        return cfg;
    }

    /**
     * @brief Initialize the subtractive post-processing config with default values.
     * @return Default configuration struct (string fields are NULL).
     */
    static inline HsBaMachinePipelineConfig_t HsBaMachineConfigDefault(void)
    {
        HsBaMachinePipelineConfig_t cfg;
        cfg.struct_size = sizeof(cfg);
        cfg.model_name = 0;
        cfg.model_path = 0;
        cfg.scan_name = 0;
        cfg.scan_path = 0;
        cfg.stock_allowance = 0.2f;
        cfg.layer_height = 0.3f;
        cfg.cutter_diameter = 6.0f;
        cfg.stepover = 2.0f;
        cfg.strategy = HSBA_MACHINE_RING;
        cfg.axis = HSBA_MACHINE_AXIS_Z;
        cfg.voxel_size = 0.0f;
        cfg.outlier_k = 0;
        cfg.output_path = 0;
        cfg.post_process_lua_script = 0;
        cfg.capture_geometry = 0;
        cfg.cancel_flag = 0;
        return cfg;
    }

    /**
     * @brief Initialize the coating post-processing config with default values.
     * @return Default configuration struct (string fields are NULL).
     */
    static inline HsBaCoatingPipelineConfig_t HsBaCoatingConfigDefault(void)
    {
        HsBaCoatingPipelineConfig_t cfg;
        cfg.struct_size = sizeof(cfg);
        cfg.model_name = 0;
        cfg.model_path = 0;
        cfg.mode = HSBA_COAT_PAINT;
        cfg.coat_thickness = 0.02f;
        cfg.zones_json = 0;
        cfg.color_source_path = 0;
        cfg.spray_pitch = 4.0f;
        cfg.spray_standoff = 20.0f;
        cfg.spray_axis = HSBA_MACHINE_AXIS_Z;
        cfg.samples_per_turn = 64;
        cfg.robot_brand = 0;
        cfg.output_path = 0;
        cfg.export_mask_images = 1;
        cfg.export_lua_script = 0;
        cfg.capture_geometry = 0;
        cfg.cancel_flag = 0;
        return cfg;
    }

    /* ========================================================================
     *  Param Store (process-parameter save/load) Types
     * ====================================================================== */

    /**
     * @brief Pipeline config kind, aligned one-to-one with PipelineConfigTag
     *        (Fdm..FileTransfer, Machine, Coating) in fileoperator/param_reflect.hpp.
     *
     * Kinds are appended only: restapi/pipeline_executor.cpp indexes its operation table
     * positionally and asserts this order, so inserting a kind in the middle silently
     * re-points every later kind at the wrong handler.
     */
    typedef enum HsBaPipelineKind
    {
        HSBA_PIPELINE_FDM = 0,       ///< FDM pipeline
        HSBA_PIPELINE_SLA,           ///< SLA pipeline
        HSBA_PIPELINE_SLS,           ///< SLS pipeline
        HSBA_PIPELINE_SLM,           ///< SLM pipeline
        HSBA_PIPELINE_LOM,           ///< LOM pipeline
        HSBA_PIPELINE_TDP,           ///< 3DP pipeline
        HSBA_PIPELINE_WAAM,          ///< WAAM pipeline
        HSBA_PIPELINE_CUSTOM,        ///< Custom Lua pipeline
        HSBA_PIPELINE_FILETRANSFER,  ///< File transfer pipeline
        HSBA_PIPELINE_MACHINE,       ///< Subtractive post-processing (cut/grind) pipeline
        HSBA_PIPELINE_COATING,       ///< Coating post-processing (paint/plating) pipeline
        HSBA_PIPELINE_KIND_COUNT     ///< Number of pipeline kinds
    } HsBaPipelineKind;

    /**
     * @brief Normalized view of any pipeline result (the C mirror of the REST SliceOutcome).
     *
     * FDM keeps its G-code in inline_content, the image/vector pipelines report their
     * artefact in output_path, and the file-transfer pipeline fills the two counters.
     * All strings are malloc-owned by the library: copy them out, then release the view
     * with HsBaFreeJobResultView.
     */
    typedef struct HsBaJobResultView
    {
        int success;             ///< Success flag (0=false, 1=true)
        int total_layers;        ///< Layer count (0 for file transfer)
        long long geometry_id;   ///< Layer-geometry snapshot id (0 = none)
        char* inline_content;    ///< G-code / robot program / Lua return text (NULL when none)
        char* output_path;       ///< export_path / output_path (NULL when none)
        char* error_message;     ///< Failure text (UTF-8, NULL when successful)
        double elapsed_seconds;  ///< Wall-clock elapsed time
        int files_transferred;   ///< File-transfer: succeeded count
        int total_files;         ///< File-transfer: requested count
    } HsBaJobResultView_t;

    /**
     * @brief ParamStore database backend (mobile platforms support SQLite only).
     */
    typedef enum HsBaParamStoreBackend
    {
        HSBA_PARAM_BACKEND_SQLITE = 0,  ///< SQLite backend
        HSBA_PARAM_BACKEND_MYSQL,       ///< MySQL backend
        HSBA_PARAM_BACKEND_POSTGRESQL   ///< PostgreSQL backend
    } HsBaParamStoreBackend;

    /**
     * @brief ParamStore connection parameters (POD).
     *        SQLite uses sqlite_path; MySQL/PostgreSQL use host/port/user/password/database.
     */
    typedef struct HsBaParamStoreConn
    {
        HsBaParamStoreBackend backend;  ///< Backend selector
        const char* sqlite_path;        ///< SQLite database file path (NULL if unused)
        const char* host;               ///< MySQL/PostgreSQL host (NULL if unused)
        const char* user;               ///< MySQL/PostgreSQL user
        const char* password;           ///< MySQL/PostgreSQL password
        const char* database;           ///< MySQL/PostgreSQL database name
        unsigned int port;              ///< MySQL/PostgreSQL port (0 = adapter default)
        const char* crypto_password;    ///< Optional at-rest encryption password (NULL = store plaintext)
    } HsBaParamStoreConn_t;

    /**
     * @brief ParamStore save/load result.
     * Must call HsBaFreeParamStoreResult to release error_message after use.
     */
    typedef struct HsBaParamStoreResult
    {
        int success;             ///< Success flag (0=false, 1=true)
        long long param_id;      ///< Save: persisted row id; Load: matched row id
        char* error_message;     ///< Error message (UTF-8, caller must free via HsBaFreeParamStoreResult)
        double elapsed_seconds;  ///< Elapsed time (seconds)
    } HsBaParamStoreResult_t;

#ifdef __cplusplus
}  // extern "C"
#endif  // __cplusplus

#endif  // !HSBA_SLICER_PIPELINE_TYPES_H
