#include "source_state.hpp"
#include "structured_layouts.hpp"
#include "../model_record.hpp"
#include <qcodex/asset_readers/iw_fastfile/physics_asset_layout.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <bit>

namespace qcodex::asset_readers::ff24::native::serialization {
    /** @brief 按 03b24230 / 03b25700 的结构、计数和引用分支展开 FF24 模型。
     * @note 根232、Surfs80、Surface224、skeletal128的字段宽度各自固定；不解释游戏运行时对象。
     * 原始几何数值解码、材质准备及 native_fields 序列化由各自消费者负责。
     */
    namespace {
        /** @brief 读取固定头内已证宽度的无符号计数，不解释相邻未知字段。 */
        bool count(SourceState &source,
            std::uint64_t header,
            std::size_t offset,
            std::size_t width,
            std::size_t &output,
            diagnostics::Failure &failure) {
            std::uint64_t value;
            if (!source.value(header + offset, width, value, failure)) {
                return false;
            }
            source.observe_model_field(header + offset, {iw_fastfile::ModelFieldRead::Kind::scalar, width});
            output = static_cast<std::size_t>(value);
            return true;
        }

        /** @brief 读取无子引用的原始数组；普通编码引用只修复槽，不重复消费 BODY。 */
        bool raw_array(SourceState &source,
            std::uint64_t slot,
            std::size_t count,
            std::size_t stride,
            std::size_t alignment_mask,
            bool presence,
            diagnostics::Failure &failure) {
            std::optional<std::uint64_t> loaded;
            return source.read_array(slot, count, stride, alignment_mask, presence, loaded, failure);
        }

        /** @brief 读取 surface 辅助描述的 u16 数组；对应 03adfbb0。 */
        bool auxiliary_fields(SourceState &source,
            std::uint64_t header,
            const iw_fastfile::RecordLayout &layout,
            diagnostics::Failure &failure) {
            std::size_t element_count;
            if (!count(source, header, layout.count_at("controls"), 2, element_count, failure)) {
                return false;
            }
            return raw_array(source, header + layout.at("controls"), element_count, 2, 1, false, failure);
        }

        /** @brief 按声明顺序绑定模型碰撞描述的子资产及尾部。 */
        bool physics_fields(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            using namespace iw_fastfile;
            const auto &layout = source.physics_asset_layouts().model_collision;
            const auto &record = layout.record;
            std::size_t dependency_count, selector;
            if (!count(source, header, record.count_at("dependencies"), 1, dependency_count, failure) ||
                !count(source, header, record.at("selector"), 1, selector, failure)) {
                return false;
            }
            for (const auto step : record.read_order) {
                const auto slot = header + record.at(model_collision_children[step]);
                switch (static_cast<ModelCollisionChild>(step)) {
                case ModelCollisionChild::source:
                    if (!source.read_asset(slot, layout.source_kind(static_cast<std::uint8_t>(selector)), failure)) {
                        return false;
                    }
                    break;
                case ModelCollisionChild::reference_10:
                case ModelCollisionChild::reference_18:
                case ModelCollisionChild::reference_20:
                    if (!source.read_asset(slot, layout.references[step - model_collision_first_reference], failure)) {
                        return false;
                    }
                    break;
                case ModelCollisionChild::dependencies:
                    if (!source.read_fields(slot,
                            dependency_count,
                            layout.dependency.size,
                            layout.dependency_alignment - 1,
                            false,
                            [&](std::uint64_t rows, diagnostics::Failure &issue) {
                        for (std::size_t index = 0; index < dependency_count; ++index) {
                            const auto entry = rows + index * layout.dependency.size;
                            if (!source.read_asset(
                                    entry + layout.dependency.at("asset"), layout.dependency_kind, issue)) {
                                return false;
                            }
                        }
                        return true;
                    },
                            failure)) {
                        return false;
                    }
                    break;
                case ModelCollisionChild::tail:
                    if (!raw_array(source, slot, 1, layout.tail.size, layout.tail_alignment - 1, false, failure)) {
                        return false;
                    }
                    break;
                }
            }
            return true;
        }

    } // namespace

    bool SourceState::read_model_record(std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Ff24::ReadModelRecord);
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if ((kind != 8 && kind != 9) || assets.size() >= 256) {
            failure = {"invalid_fastfile", "Invalid FF24 model asset scope"};
            return false;
        }
        assets.emplace_back(kind, positions);
        if (capture_model && kind == 9 && assets.size() == 1) {
            model_header = header;
        }
        const auto &layout = reader.root_layout(kind);
        if (!take(header, layout.size, failure) || !push_stream(layout.child_stream, failure)) {
            return false;
        }
        if (!(kind == 9 ? read_model_body(header, failure) : read_surface_set(header, failure))) {
            return false;
        }
        if (!pop_stream(failure)) {
            return false;
        }
        assets.pop_back();
        return true;
    }

    bool SourceState::read_shared_buffer(std::uint64_t header, diagnostics::Failure &failure) {
        const auto &layouts = reader.model_layouts();
        const auto &layout = layouts.buffer;
        std::size_t flags, byte_count;
        if (!count(*this, header, layout.at("flags"), 1, flags, failure) ||
            !count(*this, header, layout.count_at("inline_data"), 4, byte_count, failure)) {
            return false;
        }
        if (flags & layouts.shared_external_mask) {
            return true;
        }
        return push_stream(layout.child_stream, failure) &&
            raw_array(*this, header + layout.at("inline_data"), byte_count, 1, 15, false, failure) &&
            pop_stream(failure);
    }

    bool SourceState::read_surface_fields(std::uint64_t surface, diagnostics::Failure &failure) {
        const auto &layouts = reader.model_layouts();
        const auto &layout = layouts.surface;
        const auto &subdivision = layouts.subdivision;
        const auto read_child = [&](std::size_t step) {
            const auto name = model_record::surface_children[step];
            const auto slot = surface + layout.at(name);
            if (name == "shared_buffer") {
                return read_fields(
                    slot, 1, layouts.buffer.size, 7, false, [&](std::uint64_t buffer, diagnostics::Failure &failure) {
                    return read_shared_buffer(buffer, failure);
                }, failure);
            }
            if (name == "blend_shape") {
                return read_fields(
                    slot, 1, layouts.blend.size, 15, false, [&](std::uint64_t blend, diagnostics::Failure &failure) {
                    return auxiliary_fields(*this, blend, layouts.blend, failure);
                }, failure);
            }
            std::size_t length;
            if (!count(*this, surface, layout.count_at(name), 1, length, failure)) {
                return false;
            }
            if (name == "rigid_groups") {
                return raw_array(*this, slot, length, layouts.rigid.size, 1, false, failure);
            }
            if (name == "rigid_bounds") {
                return raw_array(*this, slot, length, layouts.rigid_bounds.size, 3, false, failure);
            }
            return read_fields(
                slot, length, subdivision.size, 7, true, [&](std::uint64_t children, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < length; ++index) {
                    const auto child = children + index * subdivision.size;
                    for (const auto step : subdivision.read_order) {
                        const auto field = model_record::subdivision_children[step];
                        std::size_t raw_length;
                        if (!count(*this, child, subdivision.count_at(field), 4, raw_length, failure)) {
                            return false;
                        }
                        const auto bytes = field == "edgePoints"
                            ? std::size_t(static_cast<std::uint32_t>(raw_length * 2)) * 4
                            : raw_length & ~std::size_t{3};
                        if (!push_stream(subdivision.child_stream, failure) ||
                            !raw_array(*this, child + subdivision.at(field), bytes, 1, 3, true, failure) ||
                            !pop_stream(failure)) {
                            return false;
                        }
                    }
                }
                return true;
            }, failure);
        };
        for (const auto child : layout.read_order) {
            if (!read_child(child)) {
                return false;
            }
        }
        return true;
    }

    bool SourceState::read_surface_set(std::uint64_t header, diagnostics::Failure &failure) {
        const auto &layouts = reader.model_layouts();
        const auto &layout = layouts.surface_set;
        const auto surface_array = [&](std::uint64_t slot) {
            std::size_t length;
            if (!count(*this, header, layout.count_at("surfaces"), 2, length, failure)) {
                return false;
            }
            return read_fields(slot,
                length,
                layouts.surface.size,
                15,
                true,
                [&](std::uint64_t surfaces, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < length; ++index) {
                    if (!read_surface_fields(surfaces + index * layouts.surface.size, failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        };
        for (const auto child : layout.read_order) {
            const auto field = model_record::surface_set_children[child];
            const auto slot = header + layout.at(field);
            if (field == "surfaces") {
                if (!surface_array(slot)) {
                    return false;
                }
            } else if (!read_fields(slot,
                           1,
                           layouts.buffer.size,
                           7,
                           false,
                           [&](std::uint64_t buffer, diagnostics::Failure &failure) {
                return read_shared_buffer(buffer, failure);
            },
                           failure)) {
                return false;
            }
        }
        return true;
    }

    bool SourceState::read_skeletal_fields(std::uint64_t header, diagnostics::Failure &failure) {
        const auto &model_layouts = reader.model_layouts();
        const auto &layout = model_layouts.skeletal;
        std::size_t ordinary_count, root_count, extra_count;
        if (!count(*this, header, layout.at("ordinary_bone_count"), 1, ordinary_count, failure) ||
            !count(*this, header, layout.at("root_count"), 1, root_count, failure) ||
            !count(*this, header, layout.at("extra_bone_count"), 2, extra_count, failure)) {
            return false;
        }
        const auto total_count = ordinary_count + extra_count;
        // 原读取器仅在相应指针非空时消费差量；空字段不改变推进。
        const auto child_count =
            static_cast<std::size_t>(static_cast<std::int64_t>(total_count) - static_cast<std::int64_t>(root_count));
        using Count = model_record::ChildLayout::Count;
        for (const auto child : layout.read_order) {
            const auto field = model_record::skeletal_children[child];
            const auto slot = header + layout.at(field);
            const auto &rule = model_layouts.skeleton_child(field);
            if (rule.kind) {
                if (!read_asset(slot, *rule.kind, failure)) {
                    return false;
                }
                continue;
            }
            auto length = rule.fixed_count;
            if (rule.count == Count::total) {
                length = total_count;
            } else if (rule.count == Count::children) {
                length = child_count;
            } else if (rule.count == Count::field &&
                !count(*this, header, layout.count_at(field), rule.count_width, length, failure)) {
                return false;
            }
            if (!raw_array(*this, slot, length, rule.stride, rule.alignment_mask, rule.presence, failure)) {
                return false;
            }
        }
        return true;
    }

    bool SourceState::read_model_body(std::uint64_t header, diagnostics::Failure &failure) {
        using model_record::ModelChild;
        const auto &layouts = reader.model_layouts();
        const auto &layout = layouts.model;
        const auto &lod_layout = layouts.lod;
        const auto read_configured_child = [&](std::uint64_t slot, std::string_view name, std::size_t row_count) {
            const auto &record = reader.configuration_record(name);
            return read_fields(slot,
                row_count,
                record.layout.size,
                static_cast<std::size_t>(record.constants.at("alignment") - 1),
                record.constants.at("presence") != 0,
                [&](std::uint64_t rows, diagnostics::Failure &issue) {
                for (std::size_t index = 0; index < row_count; ++index) {
                    if (!read_structured_record(*this, rows + index * record.layout.size, record, issue)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        };
        const auto read_child = [&](std::size_t step) {
            const auto field = model_record::model_children[step];
            const auto slot = header + layout.at(field);
            switch (static_cast<ModelChild>(step)) {
            case ModelChild::name:
                return read_string(slot, failure);
            case ModelChild::ordinary_weight_mask:
            case ModelChild::record_d8: {
                const auto &rule = layouts.model_child(field);
                return raw_array(
                    *this, slot, rule.fixed_count, rule.stride, rule.alignment_mask, rule.presence, failure);
            }
            case ModelChild::scriptable:
            case ModelChild::material_animation:
                return read_asset(slot, *layouts.model_child(field).kind, failure);
            case ModelChild::skeleton: {
                const auto &rule = layouts.model_child(field);
                return read_fields(slot,
                    1,
                    rule.stride,
                    rule.alignment_mask,
                    rule.presence,
                    [&](std::uint64_t skeleton, diagnostics::Failure &failure) {
                    return read_skeletal_fields(skeleton, failure);
                },
                    failure);
            }
            case ModelChild::physics: {
                const auto &layout = physics_asset_layouts().model_collision;
                return read_fields(slot,
                    1,
                    layout.record.size,
                    layout.alignment - 1,
                    false,
                    [&](std::uint64_t physics, diagnostics::Failure &issue) {
                    return physics_fields(*this, physics, issue);
                },
                    failure);
            }
            case ModelChild::packed_88:
                return read_configured_child(slot, "ModelPackedData", 1);
            case ModelChild::materials: {
                const auto &rule = layouts.model_child(field);
                std::size_t length;
                if (!count(*this, header, layout.count_at(field), rule.count_width, length, failure)) {
                    return false;
                }
                return read_fields(slot,
                    length,
                    rule.stride,
                    rule.alignment_mask,
                    rule.presence,
                    [&](std::uint64_t handles, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < length; ++index) {
                        if (!read_asset(handles + index * rule.stride, *rule.kind, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                    failure);
            }
            case ModelChild::lods: {
                const auto &rule = layouts.model_child(field);
                std::size_t length;
                if (!count(*this, header, layout.count_at(field), rule.count_width, length, failure)) {
                    return false;
                }
                return read_fields(slot,
                    length,
                    lod_layout.size,
                    rule.alignment_mask,
                    rule.presence,
                    [&](std::uint64_t lods, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < length; ++index) {
                        const auto row = lods + index * lod_layout.size;
                        const auto set_slot = row + lod_layout.at("surface_set");
                        std::uint64_t surface_set;
                        if (!read_asset(set_slot, layouts.lod_surface_kind, failure) ||
                            !value(set_slot, 8, surface_set, failure)) {
                            return false;
                        }
                        if (surface_set) {
                            std::uint64_t surfaces;
                            if (!value(surface_set + layouts.surface_set.at("surfaces"), 8, surfaces, failure) ||
                                !write(row + lod_layout.at("surf"), surfaces, 8, failure)) {
                                return false;
                            }
                        }
                    }
                    return true;
                },
                    failure);
            }
            case ModelChild::array_a0:
            case ModelChild::material_weights: {
                const auto &rule = layouts.model_child(field);
                std::size_t length;
                return count(*this, header, layout.count_at(field), rule.count_width, length, failure) &&
                    raw_array(*this, slot, length, rule.stride, rule.alignment_mask, rule.presence, failure);
            }
            case ModelChild::record_b0:
                return read_configured_child(slot, "ModelAuxiliaryData", 1);
            case ModelChild::image_records: {
                std::size_t length;
                return count(*this, header, layout.count_at(field), 2, length, failure) &&
                    read_configured_child(slot, "ModelImageRecord", length);
            }
            case ModelChild::material_rows:
                return read_configured_child(slot, "ModelMaterialRows", 1);
            case ModelChild::record_e0:
                return read_configured_child(slot, "ModelTerminalData", 1);
            }
            return false;
        };
        for (const auto step : layout.read_order) {
            if (!read_child(step)) {
                return false;
            }
        }
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native::serialization
