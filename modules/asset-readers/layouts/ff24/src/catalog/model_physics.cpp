#include "model_physics.hpp"
#include "../native/physics_asset.hpp"
#include "../native/physics_library.hpp"
#include "../native/model_record.hpp"
#include <qcodex/asset_readers/iw_fastfile/physics_asset_layout.hpp>

namespace qcodex::asset_readers::ff24::catalog_detail {
    bool model_physics(const ResolvedRecord &model,
        const asset::AssetRef &ref,
        const catalog::IReferences &references,
        Dependencies &dependencies,
        std::shared_ptr<const asset::ModelPhysics> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto &memory = model.source->records;
        const auto &collision = memory.physics_asset_layouts().model_collision;
        std::optional<std::size_t> relation;
        if (!memory.resolve(
                model.header + memory.model_layouts().model.at("physics"), collision.record.size, relation, failure)) {
            return false;
        }
        if (!relation) {
            return true;
        }
        native::ByteSpan descriptor;
        if (!memory.bytes(*relation, collision.record.size, descriptor, failure)) {
            return false;
        }
        if (descriptor[collision.record.at("selector")] == collision.ragdoll_selector) {
            failure = {"unsupported_content", "FF24 ragdoll collision relation is unverified"};
            return false;
        }
        std::optional<std::size_t> target;
        const auto &layout = memory.physics_asset_layouts().root;
        if (!memory.resolve_asset(
                *relation + collision.record.at("source"), collision.physics_kind, layout.size, target, failure)) {
            return false;
        }
        if (!target) {
            return true;
        }
        native::ByteSpan root;
        std::uint64_t key;
        if (!memory.bytes(*target, layout.size, root, failure) ||
            !native::u64(root, layout.at("registered_asset_key"), key, failure)) {
            return false;
        }

        ResolvedRecord physics_record{model.source, *target};
        asset::ModelPhysics physics;
        if (key >> 63) {
            if (!dependencies.resolve(collision.physics_kind, key, physics_record, failure)) {
                return false;
            }
            const auto &definitions = dependencies.definitions();
            const auto bound = std::ranges::find_if(definitions, [&](const auto &definition) {
                if (definition.second.type_id != "native:24:00000003" ||
                    definition.second.source_id != physics_record.source->anchor.source_id) {
                    return false;
                }
                std::size_t header;
                diagnostics::Failure ignored;
                return physics_record.source->header(definition.second, header, ignored) &&
                    header == physics_record.header;
            });
            if (bound == definitions.end()) {
                failure = {"unbound_collision_source", "FF24 external collision target has no verified occurrence"};
                return false;
            }
            physics.source = bound->second;
        } else {
            ReferenceCandidates index(*model.source, ref, references, stop);
            std::vector<const catalog::CatalogEntry *> matches;
            if (!index.find(collision.physics_kind, key, target, matches, failure)) {
                return false;
            }
            if (matches.size() != 1) {
                failure = {"unbound_collision_source", "FF24 local collision target has no unique catalog occurrence"};
                return false;
            }
            physics.source = matches.front()->ref;
        }

        const auto &physics_memory = physics_record.source->records;
        const auto &physics_layout = physics_memory.physics_asset_layouts();
        const auto &payload_layout = physics_layout.array("payload");
        const auto header = physics_record.header;
        std::uint32_t size;
        if (!physics_memory.bytes(header, physics_layout.root.size, root, failure) ||
            !native::u32(root, *payload_layout.count_at, size, failure)) {
            return false;
        }
        std::optional<std::size_t> payload;
        if (!physics_memory.resolve(header + payload_layout.slot, size, payload, failure)) {
            return false;
        }
        if (!size || !payload) {
            failure = {"unsupported_content", "FF24 collision asset has no local TAG0 geometry"};
            return false;
        }
        native::ByteSpan bytes;
        ResolvedRecord library;
        if (!physics_memory.bytes(*payload, size, bytes, failure) ||
            !dependencies.resolve(0, native::physics_asset::reflection_key, library, failure)) {
            return false;
        }
        native::physics_library::Library reflection;
        if (!native::physics_library::read_record(library.source->records, library.header, reflection, failure, stop)) {
            return false;
        }
        if (reflection.branch != native::physics_library::Branch::reflection_type) {
            failure = {"unsupported_content", "FF24 collision library is not a reflection provider"};
            return false;
        }
        auto source = std::move(physics.source);
        if (!native::physics_asset::read(
                physics_layout.legacy_payload, bytes, reflection.payload, reflection.source, physics, failure, stop)) {
            return false;
        }
        physics.source = std::move(source);
        // cod23 的直接 XModel/物理资产构造入口 0x2966160 将三轴逐项乘 1/32，
        // 保留轴序和旋转。反向用于载荷内刚体参考几何到模型局部坐标。
        constexpr float model_units_per_physics_unit = 32.f;
        physics.model_from_physics = std::array<float, 16>{model_units_per_physics_unit,
            0,
            0,
            0,
            0,
            model_units_per_physics_unit,
            0,
            0,
            0,
            0,
            model_units_per_physics_unit,
            0,
            0,
            0,
            0,
            1};
        output = std::make_shared<const asset::ModelPhysics>(std::move(physics));
        return true;
    }
}
