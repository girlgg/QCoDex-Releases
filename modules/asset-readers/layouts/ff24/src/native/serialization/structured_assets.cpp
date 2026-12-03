#include "rawfile.hpp"
#include "source_state.hpp"
#include "structured_scripts.hpp"
#include "structured_animation.hpp"
#include "structured_techniques.hpp"
#include "structured_physics.hpp"
#include "structured_effects.hpp"
#include "structured_model_auxiliary.hpp"
#include "structured_sound.hpp"
#include "structured_gameplay_config.hpp"
#include "structured_gameplay_characters.hpp"
#include "structured_gameplay_packages.hpp"
#include "structured_gameplay_behavior.hpp"
#include "structured_tables.hpp"
#include "structured_configuration.hpp"
#include "structured_material_animation.hpp"
#include "structured_world_geometry.hpp"
#include "structured_world_entities.hpp"
#include "structured_gameplay_animation.hpp"
#include "structured_vehicle.hpp"
#include "structured_ai_markup.hpp"
#include "structured_animation_nodes.hpp"
#include "structured_spatial.hpp"
#include "structured_terrain.hpp"
#include "structured_water.hpp"
#include "structured_scriptable.hpp"
#include "structured_weapons.hpp"
#include "../types.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>
#include <format>

namespace qcodex::asset_readers::ff24::native::serialization {
    bool SourceState::read_asset(std::uint64_t slot, std::uint32_t kind, diagnostics::Failure &failure) {
        if (!check_cancel(failure)) {
            return false;
        }
        if (kind >= asset_types.size()) {
            failure = {"invalid_fastfile", "FF24 asset kind is outside the format registry"};
            return false;
        }
        std::uint64_t encoded_pointer;
        if (!value(slot, 8, encoded_pointer, failure)) {
            return false;
        }
        observe_model_field(slot, {iw_fastfile::ModelFieldRead::Kind::asset, 8, 0, 0, kind});
        observe_field(slot, {.kind = iw_fastfile::ObservedField::Kind::asset, .width = 8, .asset_kind = kind});
        if (!encoded_pointer) {
            return true;
        }
        if (encoded_pointer != shared_inline && encoded_pointer != private_inline &&
            encoded_pointer != inserted_inline) {
            return alias(slot, true, failure);
        }
        if (!has_asset_layout(kind)) {
            failure = {"unsupported_fastfile_structure",
                std::format(
                    "FF24 inline asset kind {} ({}) has no known serialized layout", kind, asset_types[kind].name)};
            return false;
        }
        if (!push_stream(1, failure)) {
            return false;
        }
        const bool shared_asset = encoded_pointer == shared_inline;
        if (shared_asset && ++shared > 1024) {
            failure = {"invalid_fastfile", "FF24 shared asset nesting exceeds the source limit"};
            return false;
        }
        std::optional<std::uint64_t> inserted_slot;
        if (encoded_pointer == inserted_inline) {
            if (!push_stream(15, failure) || !align(7, failure)) {
                return false;
            }
            std::uint64_t reserved_slot;
            if (!cursor(reserved_slot, failure) || !reserve(8, failure)) {
                return false;
            }
            positions[stream] += 8;
            inserted_slot = reserved_slot;
            if (!pop_stream(failure)) {
                return false;
            }
        }
        std::uint64_t header;
        const auto alignment_mask = kind == 79 ? 31u : kind == 21 || kind == 50 || kind == 62 || kind == 78 ? 15u : 7u;
        if (!align(alignment_mask, failure) || !cursor(header, failure) || !write(slot, header, 8, failure)) {
            return false;
        }
        if (!read_asset_record(kind, header, failure)) {
            const auto &type = asset_types[kind];
            if (type.key_offset && failure.kind != diagnostics::FailureKind::cancelled) {
                std::uint64_t native_key;
                diagnostics::Failure key_failure;
                if (value(header + *type.key_offset, 8, native_key, key_failure)) {
                    failure.message +=
                        std::format(" (FF24 {} key=0x{:016x}, header=0x{:x})", type.name, native_key, header);
                }
            }
            return false;
        }
        std::uint64_t owned_header;
        if (!retain_asset(kind, header, owned_header, failure) || !write(slot, owned_header, 8, failure)) {
            return false;
        }
        if (model_header == header) {
            model_owned_header = owned_header;
        }
        if (observed_header == header) {
            observed_owned_header = owned_header;
        }
        if (inserted_slot && !write(*inserted_slot, owned_header, 8, failure)) {
            return false;
        }
        if (shared_asset) {
            --shared;
        }
        return pop_stream(failure);
    }

    bool SourceState::has_asset_layout(std::uint32_t kind) {
        switch (kind) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6:
        case 7:
        case 8:
        case 9:
        case 11:
        case 12:
        case 14:
        case 20:
        case 21:
        case 52:
        case 53:
        case 59:
        case 62:
        case 66:
        case 68:
        case 69:
        case 70:
        case 75:
        case 76:
        case 78:
        case 79:
        case 85:
        case 95:
        case 102:
        case 103:
        case 106:
        case 115:
        case 119:
        case 120:
        case 122:
        case 130:
        case 131:
        case 132:
        case 142:
        case 143:
        case 178:
        case 187:
        case 193:
        case 206:
        case 228:
        case 29:
        case 63:
        case 83:
        case 84:
        case 89:
        case 91:
        case 107:
        case 108:
        case 113:
        case 114:
        case 144:
        case 174:
        case 177:
        case 188:
        case 196:
        case 197:
        case 200:
        case 202:
        case 211:
        case 215:
        case 216:
        case 217:
        case 226:
        case 239:
        case 242:
        case 245:
        case 22:
        case 23:
        case 24:
        case 25:
        case 26:
        case 27:
        case 28:
        case 30:
        case 31:
        case 32:
        case 33:
        case 34:
        case 35:
        case 36:
        case 227:
        case 54:
        case 55:
        case 58:
        case 64:
        case 73:
        case 81:
        case 82:
        case 88:
        case 90:
        case 98:
        case 99:
        case 105:
        case 109:
        case 111:
        case 112:
        case 116:
        case 118:
        case 37:
        case 39:
        case 65:
        case 86:
        case 110:
        case 117:
        case 162:
        case 208:
        case 147:
        case 150:
        case 151:
        case 153:
        case 156:
        case 157:
        case 160:
        case 161:
        case 166:
        case 168:
        case 169:
        case 170:
        case 173:
        case 175:
        case 176:
        case 179:
        case 180:
        case 181:
        case 182:
        case 183:
        case 185:
        case 186:
        case 189:
        case 190:
        case 191:
        case 192:
        case 212:
        case 213:
        case 219:
        case 220:
        case 221:
        case 222:
        case 223:
        case 224:
        case 240:
        case 241:
        case 243:
        case 248:
        case 249:
        case 71:
        case 72:
        case 129:
        case 136:
        case 87:
        case 92:
        case 93:
        case 94:
        case 96:
        case 97:
        case 100:
        case 101:
        case 229:
        case 230:
        case 231:
        case 232:
        case 246:
        case 247:
        case 194:
        case 195:
        case 198:
        case 199:
        case 201:
        case 203:
        case 204:
        case 205:
        case 207:
        case 209:
        case 210:
        case 214:
        case 218:
        case 233:
        case 234:
        case 238:
        case 40:
        case 41:
        case 42:
        case 43:
        case 44:
        case 45:
        case 46:
        case 47:
        case 48:
        case 49:
        case 50:
        case 51:
        case 10:
        case 56:
        case 57:
        case 74:
        case 237:
        case 127:
        case 128:
        case 139:
        case 140:
        case 141:
        case 145:
        case 146:
        case 152:
        case 154:
        case 155:
        case 163:
        case 164:
        case 165:
        case 167:
        case 171:
        case 172:
        case 184:
        case 225:
        case 235:
        case 236:
        case 80:
        case 121:
        case 123:
        case 124:
        case 125:
        case 126:
        case 133:
        case 134:
        case 135:
        case 137:
        case 148:
        case 149:
        case 158:
        case 159:
        case 77:
        case 60:
        case 61:
        case 244:
            return true;
        default:
            return false;
        }
    }

    bool SourceState::read_entry(std::uint64_t entry, diagnostics::Failure &failure) {
        std::uint64_t kind;
        if (!value(entry, 4, kind, failure)) {
            return false;
        }
        if (kind >= asset_types.size()) {
            failure = {"invalid_fastfile", "FF24 asset kind is outside the format registry"};
            return false;
        }
        return read_asset(entry + 8, static_cast<std::uint32_t>(kind), failure);
    }

    bool SourceState::read_asset_record(std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        if (kind == 8 || kind == 9) {
            return read_model_record(kind, header, failure);
        }
        if (!has_asset_layout(kind) || assets.size() >= 256) {
            failure = {"invalid_fastfile", "Invalid FF24 structured asset scope"};
            return false;
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (capture_fields && assets.empty()) {
            observed_header = header;
            observed_header_size = asset_types[kind].size;
        }
        assets.emplace_back(kind, positions);
        if (!take(header, asset_types[kind].size, failure) || !push_stream(15, failure)) {
            return false;
        }
        bool loaded = false;
        switch (kind) {
        case 0:
            loaded = read_physics_library(*this, header, failure);
            break;
        case 1:
            loaded = read_physics_sfx_event(*this, header, failure);
            break;
        case 2:
            loaded = read_physics_vfx_event(*this, header, failure);
            break;
        case 3:
            loaded = read_physics_asset(*this, header, failure);
            break;
        case 4:
            loaded = read_physics_pipeline(*this, header, failure);
            break;
        case 5:
            loaded = read_physics_shape(*this, header, failure);
            break;
        case 6:
            loaded = read_physics_debug_data(*this, header, failure);
            break;
        case 62:
            loaded = read_effects(*this, header, failure);
            break;
        case 78:
            loaded = read_vector_field(*this, header, failure);
            break;
        case 79:
            loaded = read_particle_simulation(*this, header, failure);
            break;
        case 102:
            loaded = read_procedural_bones(*this, header, failure);
            break;
        case 103:
            loaded = read_dynamic_bones(*this, header, failure);
            break;
        case 120:
            loaded = read_model_detail_collision(*this, header, failure);
            break;

        case 22:
        case 23:
        case 24:
        case 25:
        case 26:
        case 27:
        case 28:
        case 30:
        case 31:
        case 32:
        case 33:
        case 34:
        case 35:
        case 36:
            loaded = read_sound_globals(*this, kind, header, failure);
            break;
        case 227:
            loaded = read_sound_curve(*this, header, failure);
            break;
        case 54:
        case 55:
        case 58:
        case 64:
        case 73:
        case 81:
        case 82:
        case 88:
        case 90:
        case 98:
        case 99:
        case 105:
        case 109:
        case 111:
        case 112:
        case 116:
        case 118:
            loaded = read_gameplay_config(*this, kind, header, failure);
            break;
        case 37:
        case 39:
            loaded = read_sound_bank(*this, header, failure);
            break;
        case 65:
        case 86:
        case 110:
        case 117:
            loaded = read_gameplay_character(*this, kind, header, failure);
            break;
        case 162:
            loaded = read_sound_modifier(*this, header, failure);
            break;
        case 208:
            loaded = read_sound_table(*this, header, failure);
            break;
        case 71:
            loaded = read_string_table(*this, header, failure);
            break;
        case 72:
            loaded = read_ddl(*this, header, failure);
            break;
        case 129:
            loaded = read_sound_bank_list(*this, header, failure);
            break;
        case 136:
            loaded = read_dlog_schema(*this, header, failure);
            break;
        case 147:
            loaded = read_codcaster_data(*this, header, failure);
            break;
        case 150:
            loaded = read_key_bindings(*this, header, failure);
            break;
        case 151:
            loaded = read_callout_ping(*this, header, failure);
            break;
        case 153:
            loaded = read_radiant_telemetry(*this, header, failure);
            break;
        case 156:
            loaded = read_scenario(*this, header, failure);
            break;
        case 157:
            loaded = read_ai_interaction(*this, header, failure);
            break;
        case 160:
            loaded = read_game_type(*this, header, failure);
            break;
        case 161:
            loaded = read_game_type_table(*this, header, failure);
            break;
        case 166:
            loaded = read_hardware_config(*this, header, failure);
            break;
        case 168:
            loaded = read_hardware_configurator_info(*this, header, failure);
            break;
        case 169:
            loaded = read_objective_data(*this, header, failure);
            break;
        case 170:
            loaded = read_font(*this, header, failure);
            break;
        case 173:
            loaded = read_game_type_stat_data(*this, header, failure);
            break;
        case 175:
            loaded = read_callout_ping_wheel(*this, header, failure);
            break;
        case 176:
            loaded = read_hardware_config_variable(*this, header, failure);
            break;
        case 179:
            loaded = read_map_info(*this, header, failure);
            break;
        case 180:
            loaded = read_map_table(*this, header, failure);
            break;
        case 181:
            loaded = read_achievement(*this, header, failure);
            break;
        case 182:
            loaded = read_achievement_list(*this, header, failure);
            break;
        case 183:
            loaded = read_material_debug_data(*this, header, failure);
            break;
        case 185:
            loaded = read_league_play_seasons(*this, header, failure);
            break;
        case 186:
            loaded = read_setting_context(*this, header, failure);
            break;
        case 189:
            loaded = read_callout_ping_metadata(*this, header, failure);
            break;
        case 190:
            loaded = read_project(*this, header, failure);
            break;
        case 191:
            loaded = read_project_table(*this, header, failure);
            break;
        case 192:
            loaded = read_game_mode(*this, header, failure);
            break;
        case 212:
            loaded = read_storage_file(*this, header, failure);
            break;
        case 213:
            loaded = read_ecs_asset(*this, header, failure);
            break;
        case 219:
            loaded = read_ai_shoot_styles_list(*this, header, failure);
            break;
        case 220:
            loaded = read_operator_list(*this, header, failure);
            break;
        case 221:
            loaded = read_operator_asset(*this, header, failure);
            break;
        case 222:
            loaded = read_operator_skin(*this, header, failure);
            break;
        case 223:
            loaded = read_dismemberment(*this, header, failure);
            break;
        case 224:
            loaded = read_conversation(*this, header, failure);
            break;
        case 240:
            loaded = read_object_store_project(*this, header, failure);
            break;
        case 241:
            loaded = read_object_store_game_mode(*this, header, failure);
            break;
        case 243:
            loaded = read_hardware_config_variable_group(*this, header, failure);
            break;
        case 248:
            loaded = read_generic_blueprint(*this, header, failure);
            break;
        case 249:
            loaded = read_download_group_set(*this, header, failure);
            break;
        case 87:
        case 92:
        case 93:
        case 94:
        case 96:
            loaded = read_gameplay_package(*this, kind, header, failure);
            break;
        case 97:
        case 100:
        case 101:
            loaded = read_gameplay_behavior(*this, kind, header, failure);
            break;
        case 229:
        case 230:
        case 231:
        case 232:
        case 246:
        case 247:
            loaded = read_material_animation(*this, kind, header, failure);
            break;
        case 194:
            loaded = read_data_reference(header + 8, failure);
            break;
        case 195:
        case 198:
        case 201:
        case 203:
        case 204:
        case 207:
        case 209:
        case 210:
        case 218:
        case 238:
            loaded = read_sound_config(*this, kind, header, failure);
            break;
        case 199:
        case 205:
        case 214:
        case 233:
        case 234:
            loaded = read_effect_table(*this, kind, header, failure);
            break;
        case 40:
            loaded = read_collision_map(*this, header, failure);
            break;
        case 41:
            loaded = read_common_map(*this, header, failure);
            break;
        case 42:
            loaded = read_glass_map(*this, header, failure);
            break;
        case 43:
            loaded = read_ai_paths(*this, header, failure);
            break;
        case 44:
            loaded = read_navigation_mesh(*this, header, failure);
            break;
        case 45:
            loaded = read_tactical_graph(*this, header, failure);
            break;
        case 46:
            loaded = read_ai_region_graphs(*this, header, failure);
            break;
        case 47:
            loaded = read_map_entities(*this, header, failure);
            break;
        case 48:
            loaded = read_map_entity_zone(*this, header, failure);
            break;
        case 49:
            loaded = read_effect_map(*this, header, failure);
            break;
        case 50:
            loaded = read_graphics_map(*this, header, failure);
            break;
        case 51:
            loaded = read_graphics_zone(*this, header, failure);
            break;
        case 10:
        case 56:
        case 57:
            loaded = read_gameplay_animation(*this, kind, header, failure);
            break;
        case 74:
        case 237:
            loaded = read_vehicle(*this, kind, header, failure);
            break;
        case 127:
            loaded = read_execution_asset(*this, header, failure);
            break;
        case 128:
            loaded = read_carry_object(*this, header, failure);
            break;
        case 139:
            loaded = read_bone_set(*this, header, failure);
            break;
        case 140:
            loaded = read_ragdoll_asset(*this, header, failure);
            break;
        case 141:
            loaded = read_physics_bone_graph(*this, header, failure);
            break;
        case 145:
            loaded = read_weapon_trigger(*this, header, failure);
            break;
        case 146:
            loaded = read_volumetric_cloud(*this, header, failure);
            break;
        case 152:
            loaded = read_light_state(*this, header, failure);
            break;
        case 163:
            loaded = read_weapon_blueprint(*this, header, failure);
            break;
        case 164:
            loaded = read_attachment_blueprint(*this, header, failure);
            break;
        case 165:
            loaded = read_moving_platform(*this, header, failure);
            break;
        case 167:
            loaded = read_time_lapse_sky(*this, header, failure);
            break;
        case 171:
            loaded = read_motion_matching_features(*this, header, failure);
            break;
        case 172:
            loaded = read_motion_matching_set(*this, header, failure);
            break;
        case 184:
            loaded = read_scriptable_variant(*this, header, failure);
            break;
        case 235:
            loaded = read_reactive_operator(*this, header, failure);
            break;
        case 236:
            loaded = read_weather_volume(*this, header, failure);
            break;
        case 154:
            loaded = read_ai_markup(*this, header, failure);
            break;
        case 155:
            loaded = read_generated_ai_markup(*this, header, failure);
            break;
        case 225:
            loaded = read_animation_node(*this, header, failure);
            break;
        case 80:
            loaded = read_streaming_info(*this, header, failure);
            break;
        case 121:
            loaded = read_stream_tree_override(*this, header, failure);
            break;
        case 123:
            loaded = read_terrain(*this, header, failure);
            break;
        case 124:
            loaded = read_vhm_data(*this, header, failure);
            break;
        case 125:
            loaded = read_vtm_surface_maps(*this, header, failure);
            break;
        case 126:
            loaded = read_collision_tile(*this, header, failure);
            break;
        case 133:
            loaded = read_dynamic_entity_list(*this, header, failure);
            break;
        case 134:
            loaded = read_effect_map_zone(*this, header, failure);
            break;
        case 135:
            loaded = read_volumetric_height_map(*this, header, failure);
            break;
        case 137:
            loaded = read_edge_list(*this, header, failure);
            break;
        case 148:
            loaded = read_water_system(*this, header, failure);
            break;
        case 149:
            loaded = read_water_buoyancy(*this, header, failure);
            break;
        case 158:
            loaded = read_map_voxelized_state(*this, header, failure);
            break;
        case 159:
            loaded = read_water_visibility(*this, header, failure);
            break;
        case 77:
            loaded = read_scriptable(*this, header, failure);
            break;
        case 60:
        case 61:
            loaded = read_weapons(*this, kind, header, failure);
            break;
        case 12:
            loaded = read_compute_shader(*this, header, failure);
            break;
        case 14:
            loaded = read_library_shader(*this, header, failure);
            break;
        case 20:
            loaded = read_technique_set(*this, header, failure);
            break;
        case 7:
            loaded = read_animation(*this, header, failure);
            break;
        case 11:
            loaded = read_material_record(header, failure);
            break;
        case 21:
            loaded = read_image_record(header, failure);
            break;
        case 131:
            // 03ae9bd5：136B decalvolumematerial 头内已有六个 image 槽。
            loaded = true;
            for (std::size_t index = 0; index < 6; ++index) {
                if (!read_asset(header + 8 + index * 8, 21, failure)) {
                    loaded = false;
                    break;
                }
            }
            break;
        case 132:
            // 03ae9a65：16B decalvolumemask 头内的 image 槽。
            loaded = read_asset(header + 8, 21, failure);
            break;
        case 53:
            // 03aeb425：lightdef 的 +8 是 iesprofile typed 槽。
            loaded = read_asset(header + 8, 52, failure);
            break;
        case 95:
            // 03ae74c9：两组各64个内嵌 VFX 槽，无额外数组读取。
            loaded = true;
            for (std::size_t index = 0; index < 128; ++index) {
                if (!read_asset(header + 8 + index * 8, 62, failure)) {
                    loaded = false;
                    break;
                }
            }
            break;
        case 115:
            loaded = read_script_bundle(*this, header, failure);
            break;
        case 119:
            loaded = read_composite_model(header, failure);
            break;
        case 142:
            loaded = read_curve(header, failure);
            break;
        case 178:
            // 03af842d：presence字表和末尾image引用；不解释电影载荷。
            loaded = read_counted_payload(header, 24, 32, 4, 8, 7, failure) && read_asset(header + 48, 21, failure);
            break;
        case 193:
            // 03b0b0dd：内嵌16B数据描述符和独立presence字节区。
            loaded = read_data_reference(header + 8, failure) && read_counted_payload(header, 40, 48, 4, 1, 0, failure);
            break;
        // 逐wrapper核实：下列格式仅有固定根字节，push15后立即pop15，不声明额外载荷。
        case 29:  // soundglobalsurfaceinfo
        case 63:  // impactfx
        case 83:  // materialstandard
        case 84:  // beam
        case 89:  // hudoutline
        case 91:  // rumblegraph
        case 107: // coverselector
        case 108: // enemyselector
        case 113: // locdmgtable
        case 114: // bulletpenetration
        case 144: // triggereffect
        case 174: // fonticon
        case 177: // zivart
        case 188: // soundevent
        case 196: // materialanimationparams
        case 197: // nameplatesettings
        case 200: // materialsfxtable
        case 202: // reactivestageset
        case 211: // shock
        case 215: // playerspawnsettings
        case 216: // playerspawninfluencer
        case 217: // soundspeakermap
        case 226: // sndmodifierset
        case 239: // ambientsfxpackage
        case 242: // proceduralbonelodsettings
        case 245: // sndmasterpreset
            loaded = true;
            break;
        case 52:
            // 03aead70：+24 presence 指定的原始字节。
            loaded = read_counted_payload(header, 24, 20, 4, 1, 0, failure);
            break;
        case 66:
            // 03ae0c30：八个脚本字符串索引已包含在固定头，不额外消费 BODY。
            loaded = true;
            break;
        case 69:
        case 70:
            // 03aefd40 / 03aefb90：脚本正文在逻辑流10，presence后按8B对齐。
            loaded = push_stream(10, failure) && read_counted_payload(header, 16, 8, 4, 1, 7, failure) &&
                pop_stream(failure);
            break;
        case 76:
            // 03af2eb0：16B对齐的原始 Lua 字节；本层不解释 Lua 内容。
            loaded = read_counted_payload(header, 16, 8, 4, 1, 15, failure, true);
            break;
        case 85:
            // 03b12b80：先按u32加1回绕，再解释有符号长度。
            loaded = read_counted_payload(header, 16, 8, 4, 1, 0, failure, true, 1);
            break;
        case 106:
            // 03b1f890：i32数量，每行12B。
            loaded = read_counted_payload(header, 8, 16, 4, 12, 3, failure, true);
            break;
        case 130:
            // 03b16bd0：u16数量，每行8B，逻辑对齐仅4B。
            loaded = read_counted_payload(header, 16, 8, 2, 8, 3, failure);
            break;
        case 143:
            // 03b22320：u32数量，每行108B。
            loaded = read_counted_payload(header, 8, 16, 4, 108, 3, failure);
            break;
        case 187:
            // 03ad99c0：i32数量，每行64B。
            loaded = read_counted_payload(header, 8, 16, 4, 64, 7, failure, true);
            break;
        case 206:
            // 03addcc0：u32数量，每行16B。
            loaded = read_counted_payload(header, 16, 8, 4, 16, 7, failure);
            break;
        case 228:
            // 03b12d20：u32长度加终止字节，保留原始32位回绕。
            loaded = read_counted_payload(header, 16, 8, 4, 1, 0, failure, false, 1);
            break;
        case 244:
            // 03af0790：u32数量，每行8B。
            loaded = read_counted_payload(header, 24, 16, 4, 8, 7, failure);
            break;
        case 59:
            // 03af2cb5：16B localize 头，+8 为原始 CString 引用。
            loaded = read_string(header + 8, failure);
            if (loaded) {
                describe_field(header + 8, "value");
            }
            break;
        case 68:
            loaded = read_rawfile(header, failure);
            break;
        case 75:
            loaded = read_netconststrings(header, failure);
            break;
        case 122:
            loaded = read_keyvaluepairs(header, failure);
            break;
        }
        if (!loaded || !pop_stream(failure)) {
            return false;
        }
        assets.pop_back();
        return true;
    }

    bool SourceState::read_notifications(
        std::uint64_t slot, std::size_t count, bool presence, diagnostics::Failure &failure) {
        // 03b21760：固定通知/属性字节保留脚本索引，不追加读取字符串正文。
        return read_fields(slot, count, 32, 7, presence, [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows + index * 32;
                std::uint64_t attribute_count;
                std::optional<std::uint64_t> payload;
                if (!value(row + 16, 4, attribute_count, failure) ||
                    !read_array(row + 24, attribute_count, 8, 3, false, payload, failure)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }

    bool SourceState::read_distribution(std::uint64_t descriptor, diagnostics::Failure &failure) {
        // 03aef9b0：声音、镜头等共享同一16B原生分布字段，保持各行原始载荷。
        std::uint64_t count;
        if (!value(descriptor + 8, 1, count, failure)) {
            return false;
        }
        return read_fields(descriptor, count, 32, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows + index * 32;
                std::uint64_t points, bytes;
                std::optional<std::uint64_t> payload;
                if (!value(row, 1, points, failure) || !read_array(row + 8, points, 8, 3, false, payload, failure) ||
                    !value(row + 16, 4, bytes, failure) ||
                    !read_array(row + 24, bytes, 1, 0, false, payload, failure)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }

    bool SourceState::read_image_array(std::uint64_t slot, std::size_t count, diagnostics::Failure &failure) {
        return read_fields(slot, count, 8, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!read_asset(rows + index * 8, 21, failure)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }

    bool SourceState::read_images(std::uint64_t descriptor, diagnostics::Failure &failure) {
        // 03aeb070：16B描述符已经在父头中，不重复读取固定字节。
        std::uint64_t count;
        return value(descriptor, 4, count, failure) && read_image_array(descriptor + 8, count, failure);
    }

    bool SourceState::read_material_record(std::uint64_t header, diagnostics::Failure &failure) {
        // 03af53b0：精确u32选择kind131/20；两个u16数组没有额外逻辑对齐。
        std::uint64_t selector, first_count, second_count, image_count, row_count;
        if (!value(header + 16, 4, selector, failure) || !value(header + 24, 1, first_count, failure) ||
            !value(header + 25, 1, second_count, failure) || !value(header + 27, 1, image_count, failure) ||
            !value(header + 28, 1, row_count, failure) ||
            !read_asset(header + 32, selector == 0x00800000 ? 131 : 20, failure)) {
            return false;
        }
        std::optional<std::uint64_t> payload;
        return read_array(header + 40, first_count, 2, 0, false, payload, failure) &&
            read_image_array(header + 48, image_count, failure) &&
            read_array(header + 56, second_count, 2, 0, false, payload, failure) &&
            read_array(header + 64, row_count, 16, 3, false, payload, failure);
    }

    bool SourceState::read_image_record(std::uint64_t header, diagnostics::Failure &failure) {
        // 03aeaf10：三个独立载荷分支；+8为alias/sentinel，+48/+56只检查presence。
        std::uint64_t flags, palette_count;
        if (!value(header + 20, 4, flags, failure) || !value(header + 40, 2, palette_count, failure)) {
            return false;
        }
        std::optional<std::uint64_t> payload;
        if (!read_array(header + 8, flags & 0x40 ? palette_count : 0, 1, 0, false, payload, failure) ||
            !read_counted_payload(header, 48, 46, 1, 24, 7, failure)) {
            return false;
        }
        if (flags & 4) {
            return true;
        }
        return push_stream(1, failure) && read_counted_payload(header, 56, 24, 4, 1, 15, failure) &&
            pop_stream(failure);
    }

    bool SourceState::read_composite_model(std::uint64_t header, diagnostics::Failure &failure) {
        // 03b23e50：三个presence数组；固定数量16/10不能改成头字段猜测。
        if (!read_string(header + 8, failure) ||
            !read_fields(header + 16, 16, 56, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < 16; ++index) {
                if (!read_asset(rows + index * 56 + 48, 9, failure)) {
                    return false;
                }
            }
            return true;
        }, failure)) {
            return false;
        }
        std::uint64_t present, count;
        if (!value(header + 24, 8, present, failure) || !value(header + 40, 4, count, failure)) {
            return false;
        }
        if (present && std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(count)) < 0) {
            failure = {"invalid_fastfile", "FF24 composite model has a negative model count"};
            return false;
        }
        if (!read_fields(header + 24, count, 48, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!read_asset(rows + index * 48, 9, failure)) {
                    return false;
                }
            }
            return true;
        }, failure)) {
            return false;
        }
        return read_fields(header + 32, 10, 56, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < 10; ++index) {
                if (!read_asset(rows + index * 56 + 48, 119, failure)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }

    bool SourceState::read_curve(std::uint64_t header, diagnostics::Failure &failure) {
        // 03ae3660 / 03ae3590：u8数量的40B数组，逐行保留三个独立载荷分支。
        std::uint64_t count;
        if (!value(header + 24, 1, count, failure)) {
            return false;
        }
        return read_fields(header + 16, count, 40, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows + index * 40;
                std::uint64_t point_count, byte_count;
                if (!value(row, 1, point_count, failure) || !value(row + 16, 4, byte_count, failure)) {
                    return false;
                }
                std::optional<std::uint64_t> payload;
                if (!read_array(row + 8, point_count, 8, 3, false, payload, failure) ||
                    !read_array(row + 24, byte_count, 1, 0, false, payload, failure) ||
                    !read_fields(row + 32, 1, 24, 7, true, [&](std::uint64_t child, diagnostics::Failure &failure) {
                    std::uint64_t child_count;
                    if (!value(child + 8, 4, child_count, failure)) {
                        return false;
                    }
                    return read_array(child + 16, child_count, 4, 3, false, payload, failure);
                }, failure)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }

    bool SourceState::push_field_context(std::array<std::uint32_t, 3> context, diagnostics::Failure &failure) {
        if (field_contexts.size() >= 1024) {
            failure = {"invalid_fastfile",
                localization::message("message.hooks.serialization_data_context_exceeds_original_depth")};
            return false;
        }
        field_contexts.push_back(context);
        return true;
    }

    bool SourceState::pop_field_context(diagnostics::Failure &failure) {
        if (field_contexts.size() <= 1) {
            failure = {"invalid_fastfile", localization::message("message.hooks.unpaired_serialization_data_context")};
            return false;
        }
        field_contexts.pop_back();
        return true;
    }

    bool SourceState::read_streamed_payload(
        std::uint64_t slot, std::uint64_t descriptor, diagnostics::Failure &failure) {
        // 03b10ab0：分离描述不是16B DataRef；无长度的非空presence仍执行零长对齐。
        std::uint64_t flags, inline_flag, bytes = 0;
        if (!value(descriptor + 4, 4, flags, failure) || !value(descriptor + 32, 1, inline_flag, failure)) {
            return false;
        }
        const bool has_bytes = (flags & 0x80000000u) != 0;
        if (has_bytes && !value(descriptor, 4, bytes, failure)) {
            return false;
        }
        std::optional<std::uint64_t> payload;
        if (has_bytes && (inline_flag & 1) != 0) {
            return push_stream(1, failure) && read_array(slot, bytes, 1, 31, true, payload, failure) &&
                pop_stream(failure);
        }
        return read_array(slot, bytes, 1, 127, true, payload, failure);
    }

    bool SourceState::read_packed_data(std::uint64_t descriptor, diagnostics::Failure &failure) {
        // 03b10dd0：数量×2先按u32回绕，然后零扩宽乘4；不使用64位数量×8替代。
        std::uint64_t count, second_count = 0;
        if (!value(descriptor + 16, 4, count, failure) ||
            !read_fields(descriptor,
                count,
                16,
                7,
                true,
                [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!read_data_reference(rows + index * 16, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) ||
            !read_counted_payload(descriptor, 8, 16, 4, 28, 3, failure) ||
            !value(descriptor + 20, 4, second_count, failure)) {
            return false;
        }
        std::optional<std::uint64_t> payload;
        return read_array(descriptor + 24, static_cast<std::uint32_t>(second_count * 2), 4, 3, true, payload, failure);
    }

    bool SourceState::read_data_reference(std::uint64_t descriptor, diagnostics::Failure &failure) {
        // 03b10bd0：默认128B逻辑对齐；显式1表示无额外对齐，16表示不切换流。
        const auto context = field_contexts.back();
        const bool switched = context[1] < 16;
        if (switched && !push_stream(context[1], failure)) {
            return false;
        }
        std::uint64_t flags, length;
        if (!value(descriptor + 12, 4, flags, failure) || !value(descriptor + 8, 4, length, failure)) {
            return false;
        }
        const auto alignment_mask = context[0] ? context[0] - 1 : 127;
        std::optional<std::uint64_t> data;
        if (!read_array(descriptor, flags & 0x80000000u ? length : 0, 1, alignment_mask, false, data, failure)) {
            return false;
        }
        return !switched || pop_stream(failure);
    }

    bool SourceState::read_counted_payload(std::uint64_t header,
        std::size_t pointer_offset,
        std::size_t count_offset,
        std::size_t count_width,
        std::size_t element_size,
        std::size_t alignment_mask,
        diagnostics::Failure &failure,
        bool signed_count,
        std::uint32_t extra) {
        std::uint64_t present;
        if (!value(header + pointer_offset, 8, present, failure)) {
            return false;
        }
        if (!present) {
            observe_field(header + pointer_offset,
                {.kind = iw_fastfile::ObservedField::Kind::array,
                    .width = 8,
                    .count_offset = count_offset,
                    .count_width = count_width,
                    .branch = "Null presence skips the payload"});
            return true;
        }
        std::uint64_t count;
        if (!value(header + count_offset, count_width, count, failure)) {
            return false;
        }
        if (extra) {
            count = static_cast<std::uint32_t>(count + extra);
        }
        if (signed_count && std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(count)) < 0) {
            failure = {"invalid_fastfile", "FF24 payload has a negative element count"};
            return false;
        }
        std::optional<std::uint64_t> payload;
        if (!read_array(header + pointer_offset, count, element_size, alignment_mask, true, payload, failure)) {
            return false;
        }
        observe_field(header + pointer_offset,
            {.kind = iw_fastfile::ObservedField::Kind::array,
                .width = 8,
                .count = count,
                .stride = element_size,
                .count_offset = count_offset,
                .count_width = count_width,
                .alignment = alignment_mask + 1,
                .branch = "Nonzero presence reads a local array"});
        return true;
    }

    bool SourceState::read_rawfile(std::uint64_t header, diagnostics::Failure &failure) {
        std::uint64_t present;
        if (!value(header + rawfile::presence, 8, present, failure)) {
            return false;
        }
        if (!present) {
            return true;
        }
        std::uint64_t compressed, plain = 0;
        if (!value(header + rawfile::compressed_size, 4, compressed, failure) ||
            (!compressed && !value(header + rawfile::plain_size, 4, plain, failure))) {
            return false;
        }
        const auto size =
            rawfile::stored_size(static_cast<std::uint32_t>(compressed), static_cast<std::uint32_t>(plain));
        std::uint64_t payload;
        return cursor(payload, failure) && write(header + rawfile::presence, payload, 8, failure) &&
            take(payload, size, failure);
    }

    bool SourceState::read_netconststrings(std::uint64_t header, diagnostics::Failure &failure) {
        // 03af8f82：40B 头，+20 的 u32 数量与 +32 的 8B CString 槽数组。
        std::uint64_t count;
        if (!value(header + 20, 4, count, failure)) {
            return false;
        }
        return read_fields(header + 32, count, 8, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!read_string(rows + index * 8, failure)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }

    bool SourceState::read_keyvaluepairs(std::uint64_t header, diagnostics::Failure &failure) {
        // 03af1d40：24B 头，+8 的 i32 数量和 +16 的 presence 数组；每行16B。
        std::uint64_t present;
        if (!value(header + 16, 8, present, failure)) {
            return false;
        }
        if (!present) {
            return true;
        }
        std::uint64_t count;
        if (!value(header + 8, 4, count, failure)) {
            return false;
        }
        if (std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(count)) < 0) {
            failure = {"invalid_fastfile", "FF24 keyvaluepairs has a negative row count"};
            return false;
        }
        return read_fields(header + 16, count, 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!read_string(rows + index * 16 + 8, failure)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }
}
