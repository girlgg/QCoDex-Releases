#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 本组配置结构共享调用约定。
     * @note 所有read函数借用唯一SourceState；调用者已进入资产帧和流15并读取固定根头。
     * 原根包装均使用流1/mask7；失败由调用者拒绝发布结果，函数不执行配置或脚本内容。
     */
    /// @brief 读取kind147的56B配置头、字符串对及scriptbundle引用，保留未知原始字段。
    bool read_codcaster_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind150的14840B头、72B与128B行及内嵌名字槽，保留未知原始字段。
    bool read_key_bindings(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind151的104B标记、图像引用及u64键数组，保留未知原始字段。
    bool read_callout_ping(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind153的152B头及九组原始presence数组，保留未知原始字段。
    bool read_radiant_telemetry(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind156的56B场景头及288B、72B、48B子记录，保留未知原始字段。
    bool read_scenario(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind157的88B交互头、脚本索引数组与AI资产引用，保留未知原始字段。
    bool read_ai_interaction(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind160的432B游戏类型、名字及typed配置，保留未知原始字段。
    bool read_game_type(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind161的32B表头、typed160及原始u32数组，保留未知原始字段。
    bool read_game_type_table(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind166的48B硬件配置及条件树，保留未知原始字段。
    bool read_hardware_config(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind168的24B头及字符串列表，保留未知原始字段。
    bool read_hardware_configurator_info(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind169的80B目标头及嵌入布局，保留未知原始字段。
    bool read_objective_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind170的88B字体及两组原始字节，保留未知原始字段。
    bool read_font(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind173的24B头与40B行，保留未知原始字段。
    bool read_game_type_stat_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind175的72B头内八个typed151槽，保留未知原始字段。
    bool read_callout_ping_wheel(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind176的56B头内三个字符串，保留未知原始字段。
    bool read_hardware_config_variable(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind179的160B地图信息与嵌入脚本对象，保留未知原始字段。
    bool read_map_info(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind180的24B头及typed179数组，保留未知原始字段。
    bool read_map_table(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind181的72B成就、三个字符串和图像，保留未知原始字段。
    bool read_achievement(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind182的32B成就列表，保留未知原始字段。
    bool read_achievement_list(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind183的24B头及原始键数组，保留未知原始字段。
    bool read_material_debug_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind185的56B赛季头与原始子数组，保留未知原始字段。
    bool read_league_play_seasons(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind186的24B头内字符串引用，保留未知原始字段。
    bool read_setting_context(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind189的24B头及typed151数组，保留未知原始字段。
    bool read_callout_ping_metadata(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind190的32B项目头及typed192数组，保留未知原始字段。
    bool read_project(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind191的24B头及typed190数组，保留未知原始字段。
    bool read_project_table(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind192的16B头内字符串引用，保留未知原始字段。
    bool read_game_mode(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind212的72B头内四个字符串，保留未知原始字段。
    bool read_storage_file(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind213的24B头及40B递归实体记录，保留未知原始字段。
    bool read_ecs_asset(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind219的24B头及typed115数组，保留未知原始字段。
    bool read_ai_shoot_styles_list(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind220的40B头及typed221数组，保留未知原始字段。
    bool read_operator_list(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind221的88B头、typed222/21与内嵌脚本对象，保留未知原始字段。
    bool read_operator_asset(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind222的80B头、图像和内嵌脚本对象，保留未知原始字段。
    bool read_operator_skin(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind223的32B头及按类型声明的特效引用，保留未知原始字段。
    bool read_dismemberment(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind224的24B头及40B/16B原始行，保留未知原始字段。
    bool read_conversation(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind240的24B头及typed212数组，保留未知原始字段。
    bool read_object_store_project(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind241的40B头及两类私有文件槽，保留未知原始字段。
    bool read_object_store_game_mode(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind243的24B头及16B带类型的参数行，保留未知原始字段。
    bool read_hardware_config_variable_group(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind248的120B蓝图、资产数组与内嵌脚本对象，保留未知原始字段。
    bool read_generic_blueprint(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind249的48B头及原始下载组声明，保留未知原始字段。
    bool read_download_group_set(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind127的128B执行配置及镜头/递归配置引用；调用合同同本组配置结构。
    bool read_execution_asset(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind128的56B携带配置内模型和gesture引用；调用合同同本组配置结构。
    bool read_carry_object(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind139的24B骨骼集合内原始脚本索引；调用合同同本组配置结构。
    bool read_bone_set(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind140的504B布娃娃配置、物理资源及原始字节；调用合同同本组配置结构。
    bool read_ragdoll_asset(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind141的48B骨骼图及原始数组；调用合同同本组配置结构。
    bool read_physics_bone_graph(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind145的56B头内两个rumble引用；调用合同同本组配置结构。
    bool read_weapon_trigger(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind146的128B云配置内三个图像；调用合同同本组配置结构。
    bool read_volumetric_cloud(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind152的128B灯光配置内三个字符串；调用合同同本组配置结构。
    bool read_light_state(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind163的488B武器蓝图及内嵌资产槽；调用合同同本组配置结构。
    bool read_weapon_blueprint(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind164的360B配件蓝图及typed引用；调用合同同本组配置结构。
    bool read_attachment_blueprint(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind165的72B移动平台配置内cinematicmotion引用；调用合同同本组配置结构。
    bool read_moving_platform(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind167的56B天空配置及两组图像槽；调用合同同本组配置结构。
    bool read_time_lapse_sky(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind171的24B头和原始24B特征行；调用合同同本组配置结构。
    bool read_motion_matching_features(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind172的48B头、特征及动画槽数组；调用合同同本组配置结构。
    bool read_motion_matching_set(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind184的96B可交互物体变体与原始映射数组；调用合同同本组配置结构。
    bool read_scriptable_variant(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind235的80B响应配置及VFX/音效资产列表；调用合同同本组配置结构。
    bool read_reactive_operator(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind236的64B天气配置内图像引用；调用合同同本组配置结构。
    bool read_weather_volume(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);

}
