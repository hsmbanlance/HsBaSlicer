/** @file PipelineConfig2Msg.cpp
 * @brief Implementations of pipeline-config-to-protobuf-message converters.
 * @author HsBa
 */
#include "PipelineConfig2Msg.hpp"

namespace HsBa::Slicer
{

void FdmConfigToMsg(const HsBaFdmPipelineConfig_t& config, HsbaProto::msg_fdm_pipeline_config* msg)
{
    if (config.model_name)
    {
        msg->set_fdm_pipe_config_model_name(config.model_name);
    }
    if (config.model_path)
    {
        msg->set_fdm_pipe_config_model_path(config.model_path);
    }

    msg->set_fdm_pipe_config_layer_height(config.layer_height);
    msg->set_fdm_pipe_config_first_layer_height(config.first_layer_height);

    msg->set_fdm_pipe_config_fill_space(config.fill_spacing);
    msg->set_fdm_pipe_config_fill_type(static_cast<HsbaProto::msg_fdm_filltype>(config.fill_mode));
    msg->set_fdm_pipe_config_fill_angle(config.fill_angle);
    msg->set_fdm_pipe_config_wall_count(config.wall_count);
    msg->set_fdm_pipe_config_top_layer_count(config.top_layer_count);
    msg->set_fdm_pipe_config_bottom_layer_count(config.bottom_layer_count);

    msg->set_fdm_pipe_config_support_enable(config.enable_support != 0);
    msg->set_fdm_pipe_config_support_angle(config.overhang_angle);
    msg->set_fdm_pipe_config_support_gap(config.support_gap);
    msg->set_fdm_pipe_config_support_support_diameter(config.support_diameter);
    msg->set_fdm_pipe_config_support_density(config.support_density);
    msg->set_fdm_pipe_config_support_pattern(static_cast<HsbaProto::msg_fdm_support_pattern>(config.support_pattern));
    msg->set_fdm_pipe_config_interface_layers(config.interface_layers);
    msg->set_fdm_pipe_config_interface_density(config.interface_density);

    msg->set_fdm_pipe_config_line_width(config.line_width);
    msg->set_fdm_pipe_config_print_speed(config.print_speed);
    msg->set_fdm_pipe_config_travel_speed(config.travel_speed);
    msg->set_fdm_pipe_config_extrusion_multiplier(config.extrusion_multiplier);

    msg->set_fdm_pipe_config_gcode_firmware(static_cast<HsbaProto::msg_fdm_gcode_firmware>(config.gcode_firmware));
    msg->set_fdm_pipe_config_nozzle_diameter(config.nozzle_diameter);
    msg->set_fdm_pipe_config_filament_diameter(config.filament_diameter);
    msg->set_fdm_pipe_config_nozzle_temp(config.nozzle_temp);
    msg->set_fdm_pipe_config_bed_temp(config.bed_temp);
    msg->set_fdm_pipe_config_retract_length(config.retract_length);
    msg->set_fdm_pipe_config_retract_speed(config.retract_speed);
    msg->set_fdm_pipe_config_first_layer_speed(config.first_layer_speed);

    if (config.support_lua_script)
    {
        msg->set_fdm_pipe_config_support_lua_script(config.support_lua_script);
    }
    if (config.support_lua_func)
    {
        msg->set_fdm_pipe_config_support_lua_func(config.support_lua_func);
    }
    if (config.infill_lua_script)
    {
        msg->set_fdm_pipe_config_infill_lua_script(config.infill_lua_script);
    }
    if (config.infill_lua_func)
    {
        msg->set_fdm_pipe_config_infill_lua_func(config.infill_lua_func);
    }

    if (config.output_path)
    {
        msg->set_fdm_pipe_config_output_path(config.output_path);
    }

    msg->set_fdm_pipe_config_spiral_mode(config.spiral_mode != 0);
    msg->set_fdm_pipe_config_randomize_start_point(config.randomize_start_point != 0);
    msg->set_fdm_pipe_config_gcode_thumbnails(config.gcode_thumbnails != 0);
    msg->set_fdm_pipe_config_gcode_thumbnail_size(config.gcode_thumbnail_size);
}

void FdmResultToMsg(const HsBaFdmPipelineResult_t& result, HsbaProto::msg_fdm_pipe_result* msg)
{
    msg->set_fdm_pipe_result_success(result.success != 0);
    msg->set_fdm_pipe_result_total_layers(result.total_layers);
    if (result.gcode_content)
    {
        msg->set_fdm_pipe_result_gcode_content(result.gcode_content);
    }
    if (result.error_message)
    {
        msg->set_fdm_pipe_result_error_message(result.error_message);
    }
    msg->set_fdm_pipe_result_elapsed_seconds(result.elapsed_seconds);
}

void SlaConfigToMsg(const HsBaSlaPipelineConfig_t& config, HsbaProto::sla_pipe_config* msg)
{
    if (config.model_name)
    {
        msg->set_sla_pipe_config_model_name(config.model_name);
    }
    if (config.model_path)
    {
        msg->set_sla_pipe_config_model_path(config.model_path);
    }

    msg->set_sla_pipe_config_layer_height(config.layer_height);
    msg->set_sla_pipe_config_first_layer_height(config.first_layer_height);

    msg->set_sla_pipe_config_bottom_exposure_time(config.bottom_exposure_time);
    msg->set_sla_pipe_config_normal_exposure_time(config.normal_exposure_time);
    msg->set_sla_pipe_config_bottom_lift_distance(config.bottom_lift_distance);
    msg->set_sla_pipe_config_lift_distance(config.lift_distance);
    msg->set_sla_pipe_config_lift_speed(config.lift_speed);
    msg->set_sla_pipe_config_retract_speed(config.retract_speed);

    msg->set_sla_pipe_config_floor_raft_offset(config.floor_raft_offset);
    msg->set_sla_pipe_config_floor_border_width(config.floor_border_width);
    msg->set_sla_pipe_config_floor_fill_spacing(config.floor_fill_spacing);
    msg->set_sla_pipe_config_floor_fill_angle(config.floor_fill_angle);
    msg->set_sla_pipe_config_floor_border_count(config.floor_border_count);
    msg->set_sla_pipe_config_floor_use_convex_hull(config.floor_use_convex_hull != 0);

    msg->set_sla_pipe_config_support_enable(config.enable_support != 0);
    msg->set_sla_pipe_config_overhang_angle(config.overhang_angle);
    msg->set_sla_pipe_config_support_gap(config.support_gap);
    msg->set_sla_pipe_config_support_diameter(config.support_diameter);
    msg->set_sla_pipe_config_support_density(config.support_density);
    msg->set_sla_pipe_config_support_pattern(static_cast<HsbaProto::sla_support_pattern>(config.support_pattern));

    if (config.support_lua_script)
    {
        msg->set_sla_pipe_config_support_lua_script(config.support_lua_script);
    }
    if (config.support_lua_func)
    {
        msg->set_sla_pipe_config_support_lua_func(config.support_lua_func);
    }
    if (config.floor_lua_script)
    {
        msg->set_sla_pipe_config_floor_lua_script(config.floor_lua_script);
    }
    if (config.floor_lua_func)
    {
        msg->set_sla_pipe_config_floor_lua_func(config.floor_lua_func);
    }
    if (config.export_lua_script)
    {
        msg->set_sla_pipe_config_export_lua_script(config.export_lua_script);
    }
    if (config.export_lua_func)
    {
        msg->set_sla_pipe_config_export_lua_func(config.export_lua_func);
    }

    if (config.output_path)
    {
        msg->set_sla_pipe_config_output_path(config.output_path);
    }
    msg->set_sla_pipe_config_output_image_type(static_cast<HsbaProto::sla_image_type>(config.image_type));
    msg->set_sla_pipe_config_output_image_width(config.image_width);
    msg->set_sla_pipe_config_output_image_height(config.image_height);
}

void SlaResultToMsg(const HsBaSlaPipelineResult_t& result, HsbaProto::sla_pipe_result* msg)
{
    msg->set_sla_pipe_result_success(result.success != 0);
    msg->set_sla_pipe_result_total_layers(result.total_layers);
    if (result.export_path)
    {
        msg->set_sla_pipe_result_export_path(result.export_path);
    }
    if (result.error_message)
    {
        msg->set_sla_pipe_result_error_message(result.error_message);
    }
    msg->set_sla_pipe_result_elapsed_seconds(result.elapsed_seconds);
}

void SlsConfigToMsg(const HsBaSlsPipelineConfig_t& config, HsbaProto::sls_pipe_config* msg)
{
    if (config.model_name)
    {
        msg->set_sls_pipe_config_model_name(config.model_name);
    }
    if (config.model_path)
    {
        msg->set_sls_pipe_config_model_path(config.model_path);
    }

    msg->set_sls_pipe_config_layer_height(config.layer_height);
    msg->set_sls_pipe_config_first_layer_height(config.first_layer_height);

    msg->set_sls_pipe_config_laser_power(config.laser_power);
    msg->set_sls_pipe_config_scan_speed(config.scan_speed);
    msg->set_sls_pipe_config_hatch_spacing(config.hatch_spacing);
    msg->set_sls_pipe_config_hatch_rotation(config.hatch_rotation);
    msg->set_sls_pipe_config_bed_temperature(config.bed_temperature);

    if (config.export_lua_script)
    {
        msg->set_sls_pipe_config_export_lua_script(config.export_lua_script);
    }
    if (config.export_lua_func)
    {
        msg->set_sls_pipe_config_export_lua_func(config.export_lua_func);
    }

    if (config.output_path)
    {
        msg->set_sls_pipe_config_output_path(config.output_path);
    }
}

void SlsResultToMsg(const HsBaSlsPipelineResult_t& result, HsbaProto::sls_pipe_result* msg)
{
    msg->set_sls_pipe_result_success(result.success != 0);
    msg->set_sls_pipe_result_total_layers(result.total_layers);
    if (result.export_path)
    {
        msg->set_sls_pipe_result_export_path(result.export_path);
    }
    if (result.error_message)
    {
        msg->set_sls_pipe_result_error_message(result.error_message);
    }
    msg->set_sls_pipe_result_elapsed_seconds(result.elapsed_seconds);
}

void FileTransferConfigToMsg(const HsBaFileTransferPipelineConfig_t& config, HsbaProto::file_transfer_pipe_config* msg)
{
    if (config.host)
    {
        msg->set_file_transfer_config_host(config.host);
    }
    if (config.port)
    {
        msg->set_file_transfer_config_port(config.port);
    }
    msg->set_file_transfer_config_pool_size(config.pool_size);

    if (config.file_paths && config.file_count > 0)
    {
        for (int i = 0; i < config.file_count; ++i)
        {
            if (config.file_paths[i])
            {
                msg->add_file_transfer_config_file_paths(config.file_paths[i]);
            }
        }
    }
}

void FileTransferResultToMsg(const HsBaFileTransferPipelineResult_t& result, HsbaProto::file_transfer_pipe_result* msg)
{
    msg->set_file_transfer_result_success(result.success != 0);
    msg->set_file_transfer_result_files_transferred(result.files_transferred);
    msg->set_file_transfer_result_total_files(result.total_files);
    if (result.error_message)
    {
        msg->set_file_transfer_result_error_message(result.error_message);
    }
    msg->set_file_transfer_result_elapsed_seconds(result.elapsed_seconds);
}

void CustomConfigToMsg(const HsBaCustomPipelineConfig_t& config, HsbaProto::custom_pipe_config* msg)
{
    if (config.pipeline_lua_script)
    {
        msg->set_custom_pipe_config_pipeline_lua_script(config.pipeline_lua_script);
    }
    if (config.pipeline_lua_source)
    {
        msg->set_custom_pipe_config_pipeline_lua_source(config.pipeline_lua_source);
    }
    if (config.entry_func)
    {
        msg->set_custom_pipe_config_entry_func(config.entry_func);
    }
    if (config.config_json)
    {
        msg->set_custom_pipe_config_config_json(config.config_json);
    }

    if (config.model_name)
    {
        msg->set_custom_pipe_config_model_name(config.model_name);
    }
    if (config.model_path)
    {
        msg->set_custom_pipe_config_model_path(config.model_path);
    }

    if (config.output_path)
    {
        msg->set_custom_pipe_config_output_path(config.output_path);
    }
}

void CustomResultToMsg(const HsBaCustomPipelineResult_t& result, HsbaProto::custom_pipe_result* msg)
{
    msg->set_custom_pipe_result_success(result.success != 0);
    msg->set_custom_pipe_result_total_layers(result.total_layers);
    if (result.output_path)
    {
        msg->set_custom_pipe_result_output_path(result.output_path);
    }
    if (result.result_string)
    {
        msg->set_custom_pipe_result_result_string(result.result_string);
    }
    if (result.error_message)
    {
        msg->set_custom_pipe_result_error_message(result.error_message);
    }
    msg->set_custom_pipe_result_elapsed_seconds(result.elapsed_seconds);
}

void SlmConfigToMsg(const HsBaSlmPipelineConfig_t& config, HsbaProto::slm_pipe_config* msg)
{
    if (config.model_name)
    {
        msg->set_slm_pipe_config_model_name(config.model_name);
    }
    if (config.model_path)
    {
        msg->set_slm_pipe_config_model_path(config.model_path);
    }

    msg->set_slm_pipe_config_layer_height(config.layer_height);
    msg->set_slm_pipe_config_first_layer_height(config.first_layer_height);

    msg->set_slm_pipe_config_laser_power(config.laser_power);
    msg->set_slm_pipe_config_scan_speed(config.scan_speed);
    msg->set_slm_pipe_config_hatch_spacing(config.hatch_spacing);
    msg->set_slm_pipe_config_hatch_rotation(config.hatch_rotation);
    msg->set_slm_pipe_config_bed_temperature(config.bed_temperature);

    msg->set_slm_pipe_config_material(static_cast<HsbaProto::slm_material>(config.material));
    msg->set_slm_pipe_config_light_source(static_cast<HsbaProto::slm_light>(config.light_source));
    msg->set_slm_pipe_config_protect_gas(static_cast<HsbaProto::slm_protect_gas>(config.protect_gas));

    if (config.export_lua_script)
    {
        msg->set_slm_pipe_config_export_lua_script(config.export_lua_script);
    }
    if (config.export_lua_func)
    {
        msg->set_slm_pipe_config_export_lua_func(config.export_lua_func);
    }

    if (config.output_path)
    {
        msg->set_slm_pipe_config_output_path(config.output_path);
    }
}

void SlmResultToMsg(const HsBaSlmPipelineResult_t& result, HsbaProto::slm_pipe_result* msg)
{
    msg->set_slm_pipe_result_success(result.success != 0);
    msg->set_slm_pipe_result_total_layers(result.total_layers);
    if (result.export_path)
    {
        msg->set_slm_pipe_result_export_path(result.export_path);
    }
    if (result.error_message)
    {
        msg->set_slm_pipe_result_error_message(result.error_message);
    }
    msg->set_slm_pipe_result_elapsed_seconds(result.elapsed_seconds);
}

void LomConfigToMsg(const HsBaLomPipelineConfig_t& config, HsbaProto::lom_pipe_config* msg)
{
    if (config.model_name)
    {
        msg->set_lom_pipe_config_model_name(config.model_name);
    }
    if (config.model_path)
    {
        msg->set_lom_pipe_config_model_path(config.model_path);
    }

    msg->set_lom_pipe_config_layer_height(config.layer_height);
    msg->set_lom_pipe_config_first_layer_height(config.first_layer_height);

    msg->set_lom_pipe_config_cut_speed(config.cut_speed);
    msg->set_lom_pipe_config_cut_margin(config.cut_margin);
    msg->set_lom_pipe_config_cut_power(config.cut_power);

    msg->set_lom_pipe_config_bond_temperature(config.bond_temperature);
    msg->set_lom_pipe_config_bond_pressure(config.bond_pressure);
    msg->set_lom_pipe_config_bond_time(config.bond_time);

    msg->set_lom_pipe_config_seal_contour(config.seal_contour != 0);
    msg->set_lom_pipe_config_cut_mode(static_cast<HsbaProto::lom_cut_mode>(config.cut_mode));

    if (config.export_lua_script)
    {
        msg->set_lom_pipe_config_export_lua_script(config.export_lua_script);
    }
    if (config.export_lua_func)
    {
        msg->set_lom_pipe_config_export_lua_func(config.export_lua_func);
    }

    if (config.output_path)
    {
        msg->set_lom_pipe_config_output_path(config.output_path);
    }
}

void LomResultToMsg(const HsBaLomPipelineResult_t& result, HsbaProto::lom_pipe_result* msg)
{
    msg->set_lom_pipe_result_success(result.success != 0);
    msg->set_lom_pipe_result_total_layers(result.total_layers);
    if (result.export_path)
    {
        msg->set_lom_pipe_result_export_path(result.export_path);
    }
    if (result.error_message)
    {
        msg->set_lom_pipe_result_error_message(result.error_message);
    }
    msg->set_lom_pipe_result_elapsed_seconds(result.elapsed_seconds);
}

void TdpConfigToMsg(const HsBaTdpPipelineConfig_t& config, HsbaProto::tdp_pipe_config* msg)
{
    if (config.model_name)
    {
        msg->set_tdp_pipe_config_model_name(config.model_name);
    }
    if (config.model_path)
    {
        msg->set_tdp_pipe_config_model_path(config.model_path);
    }

    msg->set_tdp_pipe_config_layer_height(config.layer_height);
    msg->set_tdp_pipe_config_first_layer_height(config.first_layer_height);

    msg->set_tdp_pipe_config_head_count(config.head_count);
    msg->set_tdp_pipe_config_drop_spacing(config.drop_spacing);
    msg->set_tdp_pipe_config_binder_saturation(config.binder_saturation);
    msg->set_tdp_pipe_config_ink_curing_time(config.ink_curing_time);
    msg->set_tdp_pipe_config_bed_temperature(config.bed_temperature);

    msg->set_tdp_pipe_config_binder_mode(static_cast<HsbaProto::tdp_binder_mode>(config.binder_mode));

    if (config.export_lua_script)
    {
        msg->set_tdp_pipe_config_export_lua_script(config.export_lua_script);
    }
    if (config.export_lua_func)
    {
        msg->set_tdp_pipe_config_export_lua_func(config.export_lua_func);
    }

    if (config.output_path)
    {
        msg->set_tdp_pipe_config_output_path(config.output_path);
    }

    msg->set_tdp_pipe_config_spiral_mode(config.spiral_mode != 0);
    msg->set_tdp_pipe_config_randomize_start_point(config.randomize_start_point != 0);
}

void TdpResultToMsg(const HsBaTdpPipelineResult_t& result, HsbaProto::tdp_pipe_result* msg)
{
    msg->set_tdp_pipe_result_success(result.success != 0);
    msg->set_tdp_pipe_result_total_layers(result.total_layers);
    if (result.export_path)
    {
        msg->set_tdp_pipe_result_export_path(result.export_path);
    }
    if (result.error_message)
    {
        msg->set_tdp_pipe_result_error_message(result.error_message);
    }
    msg->set_tdp_pipe_result_elapsed_seconds(result.elapsed_seconds);
}

void WaamConfigToMsg(const HsBaWaamPipelineConfig_t& config, HsbaProto::waam_pipe_config* msg)
{
    if (config.model_name)
    {
        msg->set_waam_pipe_config_model_name(config.model_name);
    }
    if (config.model_path)
    {
        msg->set_waam_pipe_config_model_path(config.model_path);
    }

    msg->set_waam_pipe_config_layer_height(config.layer_height);
    msg->set_waam_pipe_config_first_layer_height(config.first_layer_height);

    msg->set_waam_pipe_config_bead_width(config.bead_width);
    msg->set_waam_pipe_config_travel_speed(config.travel_speed);

    msg->set_waam_pipe_config_wire_feed_speed(config.wire_feed_speed);
    msg->set_waam_pipe_config_arc_current(config.arc_current);
    msg->set_waam_pipe_config_arc_voltage(config.arc_voltage);
    msg->set_waam_pipe_config_gas_flow_rate(config.gas_flow_rate);

    msg->set_waam_pipe_config_material(static_cast<HsbaProto::waam_material>(config.material));
    msg->set_waam_pipe_config_welding_process(static_cast<HsbaProto::waam_weld_process>(config.welding_process));
    msg->set_waam_pipe_config_protection(static_cast<HsbaProto::waam_protection>(config.protection));
    msg->set_waam_pipe_config_protect_gas(static_cast<HsbaProto::waam_protect_gas>(config.protect_gas));
    msg->set_waam_pipe_config_interpass_temperature(config.interpass_temperature);

    msg->set_waam_pipe_config_robot_type(static_cast<HsbaProto::waam_robot_type>(config.robot_type));

    if (config.path_lua_script)
    {
        msg->set_waam_pipe_config_path_lua_script(config.path_lua_script);
    }
    if (config.path_lua_func)
    {
        msg->set_waam_pipe_config_path_lua_func(config.path_lua_func);
    }

    if (config.output_path)
    {
        msg->set_waam_pipe_config_output_path(config.output_path);
    }

    msg->set_waam_pipe_config_spiral_mode(config.spiral_mode != 0);
    msg->set_waam_pipe_config_randomize_start_point(config.randomize_start_point != 0);
}

void WaamResultToMsg(const HsBaWaamPipelineResult_t& result, HsbaProto::waam_pipe_result* msg)
{
    msg->set_waam_pipe_result_success(result.success != 0);
    msg->set_waam_pipe_result_total_layers(result.total_layers);
    if (result.output_path)
    {
        msg->set_waam_pipe_result_output_path(result.output_path);
    }
    if (result.error_message)
    {
        msg->set_waam_pipe_result_error_message(result.error_message);
    }
    msg->set_waam_pipe_result_elapsed_seconds(result.elapsed_seconds);
}

void MachineConfigToMsg(const HsBaMachinePipelineConfig_t& config, HsbaProto::machine_pipe_config* msg)
{
    if (config.model_name)
    {
        msg->set_machine_pipe_config_model_name(config.model_name);
    }
    if (config.model_path)
    {
        msg->set_machine_pipe_config_model_path(config.model_path);
    }
    if (config.scan_name)
    {
        msg->set_machine_pipe_config_scan_name(config.scan_name);
    }
    if (config.scan_path)
    {
        msg->set_machine_pipe_config_scan_path(config.scan_path);
    }

    msg->set_machine_pipe_config_stock_allowance(config.stock_allowance);
    msg->set_machine_pipe_config_layer_height(config.layer_height);
    msg->set_machine_pipe_config_cutter_diameter(config.cutter_diameter);
    msg->set_machine_pipe_config_stepover(config.stepover);

    msg->set_machine_pipe_config_strategy(static_cast<HsbaProto::machine_strategy>(config.strategy));
    msg->set_machine_pipe_config_axis(static_cast<HsbaProto::machine_axis>(config.axis));

    msg->set_machine_pipe_config_voxel_size(config.voxel_size);
    msg->set_machine_pipe_config_outlier_k(config.outlier_k);

    if (config.output_path)
    {
        msg->set_machine_pipe_config_output_path(config.output_path);
    }
    if (config.post_process_lua_script)
    {
        msg->set_machine_pipe_config_post_process_lua_script(config.post_process_lua_script);
    }
}

void MachineResultToMsg(const HsBaMachinePipelineResult_t& result, HsbaProto::machine_pipe_result* msg)
{
    msg->set_machine_pipe_result_success(result.success != 0);
    msg->set_machine_pipe_result_total_layers(result.total_layers);
    if (result.output_path)
    {
        msg->set_machine_pipe_result_output_path(result.output_path);
    }
    if (result.error_message)
    {
        msg->set_machine_pipe_result_error_message(result.error_message);
    }
    msg->set_machine_pipe_result_elapsed_seconds(result.elapsed_seconds);
    msg->set_machine_pipe_result_scan_point_count(result.scan_point_count);
    msg->set_machine_pipe_result_removed_volume(result.removed_volume);
}

void CoatingConfigToMsg(const HsBaCoatingPipelineConfig_t& config, HsbaProto::coating_pipe_config* msg)
{
    if (config.model_name)
    {
        msg->set_coating_pipe_config_model_name(config.model_name);
    }
    if (config.model_path)
    {
        msg->set_coating_pipe_config_model_path(config.model_path);
    }

    msg->set_coating_pipe_config_mode(static_cast<HsbaProto::coating_mode>(config.mode));
    msg->set_coating_pipe_config_coat_thickness(config.coat_thickness);
    if (config.zones_json)
    {
        msg->set_coating_pipe_config_zones_json(config.zones_json);
    }
    if (config.color_source_path)
    {
        msg->set_coating_pipe_config_color_source_path(config.color_source_path);
    }

    msg->set_coating_pipe_config_spray_pitch(config.spray_pitch);
    msg->set_coating_pipe_config_spray_standoff(config.spray_standoff);
    msg->set_coating_pipe_config_spray_axis(static_cast<HsbaProto::coating_axis>(config.spray_axis));
    msg->set_coating_pipe_config_samples_per_turn(config.samples_per_turn);
    if (config.robot_brand)
    {
        msg->set_coating_pipe_config_robot_brand(config.robot_brand);
    }

    if (config.output_path)
    {
        msg->set_coating_pipe_config_output_path(config.output_path);
    }
    msg->set_coating_pipe_config_export_mask_images(config.export_mask_images != 0);
    if (config.export_lua_script)
    {
        msg->set_coating_pipe_config_export_lua_script(config.export_lua_script);
    }
}

void CoatingResultToMsg(const HsBaCoatingPipelineResult_t& result, HsbaProto::coating_pipe_result* msg)
{
    msg->set_coating_pipe_result_success(result.success != 0);
    msg->set_coating_pipe_result_total_layers(result.total_layers);
    if (result.output_path)
    {
        msg->set_coating_pipe_result_output_path(result.output_path);
    }
    if (result.error_message)
    {
        msg->set_coating_pipe_result_error_message(result.error_message);
    }
    msg->set_coating_pipe_result_elapsed_seconds(result.elapsed_seconds);
    msg->set_coating_pipe_result_zone_count(result.zone_count);
    msg->set_coating_pipe_result_coat_volume(result.coat_volume);
    if (result.mask_dir)
    {
        msg->set_coating_pipe_result_mask_dir(result.mask_dir);
    }
    msg->set_coating_pipe_result_color_channel_count(result.color_channel_count);
}

}  // namespace HsBa::Slicer
