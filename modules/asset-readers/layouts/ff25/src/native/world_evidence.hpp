#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/serialization/binary.hpp>
#include <qcodex/asset/model.hpp>
#include <optional>

namespace qcodex::asset_readers::ff25::native {
    /// @brief 原始 world buffer 的外部来源；数值 key 不经过名称或字符串替换。
    struct WorldExternalSource {
        std::string path, input_sha256;
        std::uint64_t native_key = 0;
    };
    /// @brief transient_zone / resident_shared 的原始布局依据；各类字段只在对应来源出现。
    struct WorldDrawSource {
        std::string kind;
        std::optional<std::uint32_t> zone_slot;
        std::optional<serialization::Binary> zone_row;
        std::optional<WorldExternalSource> external_source;
        std::optional<std::uint32_t> slot, declared_slots;
        std::optional<serialization::Binary> shared_row;
    };
    /// @brief 世界通道的解码证据，offset 以字节计；未解码状态不携带 values。
    template<class T> struct WorldChannel {
        std::string state = "absent";
        std::optional<std::uint32_t> offset;
        std::optional<std::string> reason;
        std::optional<std::vector<T>> values;
    };
    using WorldWordChannel = WorldChannel<std::uint32_t>;
    using WorldUvChannel = WorldChannel<std::vector<std::array<std::uint32_t, 2>>>;
    /// @brief 世界索引的实际发布状态；解析字段在 unresolved / not_inspected 状态缺省。
    struct WorldIndices {
        std::string state = "not_inspected";
        std::optional<std::string> reason;
        std::optional<std::uint32_t> surface_index, zone_slot;
        std::optional<WorldDrawSource> index_source, packed_source;
        std::optional<serialization::Binary> table_rows, lookup_words, packed_bytes;
        std::optional<std::array<std::uint32_t, 3>> native_to_preview;
    };
    /// @brief ff25.world_mesh/2 私有记录，保留原始行、位模式及 native 索引的独立来源。
    struct WorldSnapshot {
        serialization::Binary surface_row, ugb_row, bounds_row;
        std::uint64_t vertex_buffer_bytes = 0;
        std::uint32_t source_uv_layers = 0;
        WorldWordChannel qtangents;
        WorldUvChannel uv_layers;
        WorldWordChannel packed_colors;
        std::vector<WorldWordChannel> packed_normal_transforms;
        WorldIndices native_indices;
        /// @brief UGB +0x54 指向的原位移输入，每顶点为两个小端 binary16。旧归档未保留此流。
        std::optional<serialization::Binary> packed_displacement;
    };
    /// @brief 完整解码所属提供方载荷；失败不发布部分记录，二进制字段严格要求 byte string。
    bool read_world_snapshot(const asset::ProviderPayload &, WorldSnapshot &, diagnostics::Failure &);
}
template<> struct glz::meta<qcodex::asset_readers::ff25::native::WorldDrawSource> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        }
        return false;
    }
};
template<class V> struct glz::meta<qcodex::asset_readers::ff25::native::WorldChannel<V>> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        }
        return false;
    }
};
namespace qcodex::asset_readers::ff25::native::world_evidence_wire {
    /// @brief 仅在同步 CBOR 写出期间借用发布状态字段，不延长原始记录寿命。
    struct DrawTransient {
        std::string_view kind;
        const std::optional<std::uint32_t> *zone_slot;
        const std::optional<serialization::Binary> *zone_row;
    };
    struct DrawExternalTransient {
        std::string_view kind;
        const std::optional<std::uint32_t> *zone_slot;
        const std::optional<serialization::Binary> *zone_row;
        const WorldExternalSource *external_source;
    };
    struct DrawResident {
        std::string_view kind;
        const std::optional<std::uint32_t> *slot, *declared_slots;
        const std::optional<serialization::Binary> *shared_row;
    };
    template<class T> struct ChannelDecoded {
        std::string_view state;
        const std::optional<std::uint32_t> *offset;
        const std::optional<std::vector<T>> *values;
    };
    struct ChannelUnresolved {
        std::string_view state;
        const std::optional<std::uint32_t> *offset;
        const std::optional<std::string> *reason;
    };
    struct State {
        std::string_view state;
    };
    struct Unresolved {
        std::string_view state;
        const std::optional<std::string> *reason;
    };
    struct Parsed {
        std::string_view state;
        const std::optional<std::uint32_t> *surface_index, *zone_slot;
        const std::optional<WorldDrawSource> *index_source, *packed_source;
        const std::optional<serialization::Binary> *table_rows, *lookup_words, *packed_bytes;
        const std::optional<std::array<std::uint32_t, 3>> *native_to_preview;
    };
}
template<> struct glz::to<glz::CBOR, qcodex::asset_readers::ff25::native::WorldIndices> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        namespace wire = qcodex::asset_readers::ff25::native::world_evidence_wire;
        if (value.state == "not_inspected") {
            glz::serialize<glz::CBOR>::op<Options>(wire::State{value.state}, context, buffer, index);
        } else if (value.state == "unresolved") {
            glz::serialize<glz::CBOR>::op<Options>(
                wire::Unresolved{value.state, &value.reason}, context, buffer, index);
        } else {
            glz::serialize<glz::CBOR>::op<Options>(wire::Parsed{value.state,
                                                       &value.surface_index,
                                                       &value.zone_slot,
                                                       &value.index_source,
                                                       &value.packed_source,
                                                       &value.table_rows,
                                                       &value.lookup_words,
                                                       &value.packed_bytes,
                                                       &value.native_to_preview},
                context,
                buffer,
                index);
        }
    }
};

template<> struct glz::to<glz::CBOR, qcodex::asset_readers::ff25::native::WorldDrawSource> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        namespace wire = qcodex::asset_readers::ff25::native::world_evidence_wire;
        if (value.kind == "transient_zone") {
            if (value.external_source) {
                glz::serialize<glz::CBOR>::op<Options>(
                    wire::DrawExternalTransient{value.kind, &value.zone_slot, &value.zone_row, &*value.external_source},
                    context,
                    buffer,
                    index);
            } else {
                glz::serialize<glz::CBOR>::op<Options>(
                    wire::DrawTransient{value.kind, &value.zone_slot, &value.zone_row}, context, buffer, index);
            }
        } else {
            glz::serialize<glz::CBOR>::op<Options>(
                wire::DrawResident{value.kind, &value.slot, &value.declared_slots, &value.shared_row},
                context,
                buffer,
                index);
        }
    }
};
template<class T> struct glz::to<glz::CBOR, qcodex::asset_readers::ff25::native::WorldChannel<T>> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        namespace wire = qcodex::asset_readers::ff25::native::world_evidence_wire;
        if (value.state == "decoded") {
            glz::serialize<glz::CBOR>::op<Options>(
                wire::ChannelDecoded<T>{value.state, &value.offset, &value.values}, context, buffer, index);
        } else if (value.state == "unresolved") {
            glz::serialize<glz::CBOR>::op<Options>(
                wire::ChannelUnresolved{value.state, &value.offset, &value.reason}, context, buffer, index);
        } else {
            glz::serialize<glz::CBOR>::op<Options>(wire::State{value.state}, context, buffer, index);
        }
    }
};
