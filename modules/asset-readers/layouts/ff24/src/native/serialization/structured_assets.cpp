#include "rawfile.hpp"
#include "source_state.hpp"
#include "../material_layout.hpp"
#include "../image_layout.hpp"
#include "../sndasset.hpp"
#include "../text_layout.hpp"
#include "../xanim_layout.hpp"
#include "structured_scripts.hpp"
#include "structured_animation.hpp"
#include "structured_techniques.hpp"
#include "structured_physics.hpp"
#include "structured_sound.hpp"
#include "structured_tables.hpp"
#include "structured_layouts.hpp"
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
            const auto &type = reader.root_layout(kind);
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
        case 199:
        case 205:
        case 195:
        case 198:
        case 201:
        case 203:
        case 204:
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
            observed_header_size = reader.root_layout(kind).size;
        }
        assets.emplace_back(kind, positions);
        const auto &layout = reader.root_layout(kind);
        if (!take(header, layout.size, failure) || !push_stream(layout.child_stream, failure)) {
            return false;
        }
        if (!read_asset_children(kind, header, failure) || !pop_stream(failure)) {
            return false;
        }
        assets.pop_back();
        return true;
    }

    bool SourceState::read_asset_children(std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        const auto &layout = reader.root_layout(kind);
        if (layout.fixed_body) {
            return true;
        }
        if (layout.structured) {
            return read_structured_record(*this, header, *layout.structured, failure);
        }
        if (const auto &payload = layout.payload) {
            if (payload->stream && !push_stream(*payload->stream, failure)) {
                return false;
            }
            return read_counted_payload(header,
                       payload->slot,
                       payload->count_offset,
                       payload->count_width,
                       payload->stride,
                       payload->alignment - 1,
                       failure,
                       payload->signed_count,
                       payload->extra_count) &&
                (!payload->stream || pop_stream(failure));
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
        case 71:
            loaded = read_string_table(*this, header, reader.string_table_layout(), failure);
            break;
        case 140:
            loaded = read_ragdoll_asset(*this, header, failure);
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
        case 115:
            loaded = read_script_bundle(*this, header, failure);
            break;
        case 193: {
            // 03b0b0dd：内嵌16B数据描述符和独立presence字节区。
            const auto &sound = reader.sound_layout();
            const auto &layout = sound.root;
            loaded = true;
            for (const auto child : layout.read_order) {
                if (child == 0) {
                    loaded = read_data_reference(header + layout.at("resident_backing"),
                        header + layout.at("resident_flags"),
                        header + layout.at("resident_length"),
                        sound.backing_inline_mask,
                        sound.backing_alignment,
                        failure);
                } else {
                    loaded = read_counted_payload(header,
                        layout.at("inline_preload"),
                        layout.count_at("inline_preload"),
                        4,
                        1,
                        sound.preload_alignment - 1,
                        failure);
                }
                if (!loaded) {
                    break;
                }
            }
            break;
        }
        case 59: {
            // 03af2cb5：16B localize 头，+8 为原始 CString 引用。
            const auto slot = header + reader.text_layouts().localize.at("value");
            loaded = read_string(slot, failure);
            if (loaded) {
                describe_field(slot, "value");
            }
            break;
        }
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
        return loaded;
    }

    bool SourceState::read_notifications(
        std::uint64_t slot, std::size_t count, bool presence, diagnostics::Failure &failure) {
        // 03b21760：固定通知/属性字节保留脚本索引，不追加读取字符串正文。
        const auto &layouts = reader.animation_layout();
        const auto &layout = layouts.notify;
        return read_fields(slot,
            count,
            layout.size,
            layouts.notify_alignment - 1,
            presence,
            [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows + index * layout.size;
                std::uint64_t attribute_count;
                std::optional<std::uint64_t> payload;
                if (!value(row + layout.count_at("parameters"), 4, attribute_count, failure) ||
                    !read_array(row + layout.at("parameters"),
                        attribute_count,
                        layouts.parameter.size,
                        layouts.parameter_alignment - 1,
                        false,
                        payload,
                        failure)) {
                    return false;
                }
            }
            return true;
        },
            failure);
    }

    bool SourceState::read_distribution(std::uint64_t descriptor, diagnostics::Failure &failure) {
        return read_configuration_record(descriptor, "Distribution", failure);
    }

    bool SourceState::read_configuration_record(
        std::uint64_t header, std::string_view name, diagnostics::Failure &failure) {
        return read_structured_record(*this, header, reader.configuration_record(name), failure);
    }

    bool SourceState::read_configuration_reference(std::uint64_t slot,
        std::string_view name,
        std::size_t alignment_mask,
        bool presence,
        diagnostics::Failure &failure) {
        const auto &record = reader.configuration_record(name);
        return read_fields(slot,
            1,
            record.layout.size,
            alignment_mask,
            presence,
            [&](std::uint64_t body, diagnostics::Failure &issue) {
            return read_structured_record(*this, body, record, issue);
        },
            failure);
    }

    bool SourceState::read_image_array(std::uint64_t slot, std::size_t count, diagnostics::Failure &failure) {
        const auto &array = *reader.configuration_record("ImageArrayDescriptor").child("images");
        return read_fields(slot,
            count,
            array.stride,
            array.alignment - 1,
            array.presence,
            [&](std::uint64_t rows, diagnostics::Failure &issue) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!read_structured_record(*this, rows + index * array.stride, *array.element, issue)) {
                    return false;
                }
            }
            return true;
        },
            failure);
    }

    bool SourceState::read_images(std::uint64_t descriptor, diagnostics::Failure &failure) {
        return read_configuration_record(descriptor, "ImageArrayDescriptor", failure);
    }

    bool SourceState::read_material_record(std::uint64_t header, diagnostics::Failure &failure) {
        // 03af53b0：精确 u32 选择 kind131/20，引用和子体继续共用原生绑定。
        const auto &layout = reader.material_layout();
        const auto &root = layout.root;
        std::uint64_t selector;
        if (!value(header + root.at("technique_selector"), 4, selector, failure)) {
            return false;
        }
        const std::array<const iw_fastfile::RecordLayout *, 4> rows{
            &layout.image_binding, &layout.image, &layout.constant_index, &layout.value};
        std::array<std::uint64_t, rows.size()> counts;
        for (std::size_t i = 0; i < counts.size(); ++i) {
            if (!value(header + root.count_at(material_children[i + 1]), 1, counts[i], failure)) {
                return false;
            }
        }
        for (const auto child : root.read_order) {
            const auto slot = header + root.at(material_children[child]);
            if (child == static_cast<std::size_t>(MaterialChild::technique)) {
                if (!read_asset(slot, selector == layout.decal_selector ? 131 : 20, failure)) {
                    return false;
                }
                continue;
            }
            const auto index = child - 1;
            const auto count = counts[index];
            const auto stride = rows[index]->size;
            const auto alignment = layout.alignments[index] - 1;
            if (child == static_cast<std::size_t>(MaterialChild::images)) {
                if (!read_fields(
                        slot, count, stride, alignment, false, [&](std::uint64_t array, diagnostics::Failure &issue) {
                    for (std::size_t n = 0; n < count; ++n) {
                        if (!read_asset(array + n * stride + layout.image.at("asset"), 21, issue)) {
                            return false;
                        }
                    }
                    return true;
                }, failure)) {
                    return false;
                }
            } else {
                std::optional<std::uint64_t> payload;
                if (!read_array(slot, count, stride, alignment, false, payload, failure)) {
                    return false;
                }
            }
        }
        return true;
    }

    bool SourceState::read_image_record(std::uint64_t header, diagnostics::Failure &failure) {
        // 03aeaf10：三个独立载荷分支；+8为alias/sentinel，+48/+56只检查presence。
        const auto &layouts = reader.image_layout();
        const auto &layout = layouts.root;
        const auto &wire = layouts.coordinates;
        std::uint64_t flags, palette_count;
        if (!value(header + wire.flags, 4, flags, failure) ||
            !value(header + layout.count_at("palette"), 2, palette_count, failure)) {
            return false;
        }
        for (const auto step : layout.read_order) {
            const auto slot = wire.source_slots[step];
            if (step == 0) {
                std::optional<std::uint64_t> payload;
                if (!read_array(header + slot,
                        flags & layouts.palette_mask ? palette_count : 0,
                        1,
                        0,
                        false,
                        payload,
                        failure)) {
                    return false;
                }
            } else if (step == 1) {
                if (!read_counted_payload(header,
                        slot,
                        wire.stream_count,
                        1,
                        wire.stream_stride,
                        layouts.stream_table_alignment - 1,
                        failure)) {
                    return false;
                }
            } else if (!(flags & wire.streamed_mask) &&
                (!push_stream(layouts.resident_stream, failure) ||
                    !read_counted_payload(
                        header, slot, wire.resident_bytes, 4, 1, layouts.resident_alignment - 1, failure) ||
                    !pop_stream(failure))) {
                return false;
            }
        }
        return true;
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

    bool SourceState::read_streamed_payload(std::uint64_t descriptor, diagnostics::Failure &failure) {
        const auto &record = reader.configuration_record("StreamedPayload40");
        const auto &field = *record.child("payload");
        return read_streamed_payload(descriptor + field.offset, descriptor, field, failure);
    }

    bool SourceState::read_streamed_payload(
        std::uint64_t slot, std::uint64_t descriptor, const StructuredField &field, diagnostics::Failure &failure) {
        // 03b10ab0：分离描述不是16B DataRef；无长度的非空presence仍执行零长对齐。
        std::uint64_t flags, inline_flag, bytes = 0;
        if (!value(descriptor + field.flags_offset, 4, flags, failure) ||
            !value(descriptor + field.selector_offset, field.selector_width, inline_flag, failure)) {
            return false;
        }
        const bool has_bytes = (flags & field.payload_mask) != 0;
        if (has_bytes && !value(descriptor + field.count_offset, field.count_width, bytes, failure)) {
            return false;
        }
        std::optional<std::uint64_t> payload;
        if (has_bytes && (inline_flag & field.inline_mask) != 0) {
            return push_stream(field.inline_stream, failure) &&
                read_array(slot, bytes, 1, field.inline_alignment - 1, true, payload, failure) && pop_stream(failure);
        }
        return read_array(slot, bytes, 1, field.alignment - 1, true, payload, failure);
    }

    bool SourceState::read_data_reference(std::uint64_t descriptor, diagnostics::Failure &failure) {
        // 03b10bd0：默认128B逻辑对齐；显式1表示无额外对齐，16表示不切换流。
        return read_configuration_record(descriptor, "DataReference", failure);
    }

    bool SourceState::read_data_reference(std::uint64_t slot,
        std::uint64_t flags_slot,
        std::uint64_t length_slot,
        std::uint32_t inline_mask,
        std::size_t default_alignment,
        diagnostics::Failure &failure) {
        const auto context = field_contexts.back();
        const bool switched = context[1] < 16;
        if (switched && !push_stream(context[1], failure)) {
            return false;
        }
        std::uint64_t flags, length;
        if (!value(flags_slot, 4, flags, failure) || !value(length_slot, 4, length, failure)) {
            return false;
        }
        const auto alignment_mask = context[0] ? context[0] - 1 : default_alignment - 1;
        std::optional<std::uint64_t> data;
        if (!read_array(slot, flags & inline_mask ? length : 0, 1, alignment_mask, false, data, failure)) {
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
        count = CountedPayload::element_count(count, extra);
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
        const auto &layout = reader.rawfile_layout();
        const auto slot = header + layout.record.at("payload_slot");
        if (!value(slot, 8, present, failure)) {
            return false;
        }
        if (!present) {
            return true;
        }
        std::uint64_t compressed, plain = 0;
        if (!value(header + layout.record.at("compressed_payload_length"), 4, compressed, failure) ||
            (!compressed && !value(header + layout.record.at("plain_payload_length"), 4, plain, failure))) {
            return false;
        }
        const auto size = layout.stored_size(static_cast<std::uint32_t>(compressed), static_cast<std::uint32_t>(plain));
        std::uint64_t payload;
        return cursor(payload, failure) && write(slot, payload, 8, failure) && take(payload, size, failure);
    }

    bool SourceState::read_netconststrings(std::uint64_t header, diagnostics::Failure &failure) {
        // 03af8f82：40B 头，+20 的 u32 数量与 +32 的 8B CString 槽数组。
        const auto &layouts = reader.text_layouts();
        const auto &layout = layouts.netconststrings;
        const auto &row = layouts.string_row;
        const auto slot = header + layout.at("strings");
        std::uint64_t count;
        if (!value(header + layout.count_at("strings"), 4, count, failure)) {
            return false;
        }
        if (!read_fields(slot,
                count,
                row.size,
                layouts.string_alignment - 1,
                false,
                [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto value_slot = rows + index * row.size + row.at("value");
                if (!read_string(value_slot, failure)) {
                    return false;
                }
                describe_field(value_slot, "value");
            }
            return true;
        },
                failure)) {
            return false;
        }
        describe_field(slot, "strings", "string_count");
        return true;
    }

    bool SourceState::read_keyvaluepairs(std::uint64_t header, diagnostics::Failure &failure) {
        // 03af1d40：24B 头，+8 的 i32 数量和 +16 的 presence 数组；每行16B。
        const auto &layouts = reader.text_layouts();
        const auto &layout = layouts.keyvaluepairs;
        const auto &row = layouts.key_value_row;
        const auto slot = header + layout.at("pairs");
        std::uint64_t present;
        if (!value(slot, 8, present, failure)) {
            return false;
        }
        if (!present) {
            return true;
        }
        std::uint64_t count;
        if (!value(header + layout.count_at("pairs"), 4, count, failure)) {
            return false;
        }
        if (std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(count)) < 0) {
            failure = {"invalid_fastfile", "FF24 keyvaluepairs has a negative row count"};
            return false;
        }
        if (!read_fields(slot,
                count,
                row.size,
                layouts.key_value_alignment - 1,
                true,
                [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto value_slot = rows + index * row.size + row.at("value");
                if (!read_string(value_slot, failure)) {
                    return false;
                }
                describe_field(value_slot, "value");
            }
            return true;
        },
                failure)) {
            return false;
        }
        describe_field(slot, "pairs", "pair_count");
        return true;
    }
}
