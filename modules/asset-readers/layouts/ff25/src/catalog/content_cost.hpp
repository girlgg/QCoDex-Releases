#pragma once
#include <qcodex/asset/script_graph.hpp>
#include <qcodex/asset/source.hpp>

namespace qcodex::asset_readers::ff25::catalog_detail {
    /**
     * @brief 提供方的近似 CPU 保留字节：主要容器容量、原生载荷和每项元数据余量。
     * @note 不使用磁盘长度；共享子对象按每个根完整计费，lease 的文件句柄不代表整个磁盘文件。
     * 字符串、容器节点及小型诊断按每项 512 字节余量估计，非堆分配器精确测量。
     */
    template<class T> std::uint64_t container_cost(const std::vector<T> &values) {
        return std::uint64_t(values.capacity()) * sizeof(T);
    }
    inline std::uint64_t image_cost(const asset::ImageData &v) {
        // 两种原生存储互斥，按实际保留容量计费，不再为选中 mip 额外计一份副本。
        auto bytes = (v.native_mips().empty() ? container_cost(v.native_payload()) : 0) + container_cost(v.rgba) +
            container_cost(v.native_mips());
        for (const auto &mip : v.native_mips()) {
            bytes += container_cost(mip.bytes);
        }
        return bytes;
    }
    inline std::uint64_t property_cost(const std::vector<asset::SourceProperty> &fields) {
        auto bytes = container_cost(fields);
        for (const auto &field : fields) {
            bytes += field.name.capacity() + std::visit([](const auto &values) {
                return values.capacity() * sizeof(typename std::decay_t<decltype(values)>::value_type);
            }, field.value);
        }
        return bytes;
    }
    inline std::uint64_t mesh_cost(const asset::MeshData &v) {
        auto bytes = container_cost(v.positions) + container_cost(v.triangles) + container_cost(v.payload.bytes);
        if (v.normals) {
            bytes += container_cost(*v.normals);
        }
        if (v.tangents) {
            bytes += container_cost(*v.tangents);
        }
        bytes += container_cost(v.uv_layers) + container_cost(v.color_layers) + property_cost(v.source_properties);
        for (const auto &layer : v.uv_layers) {
            bytes += container_cost(layer);
        }
        for (const auto &layer : v.color_layers) {
            bytes += container_cost(layer);
        }
        if (v.skin) {
            bytes += container_cost(v.skin->joints) + container_cost(v.skin->weights);
        }
        return bytes;
    }
    inline std::uint64_t appearance_cost(const asset::AppearanceData &v) {
        auto bytes = container_cost(v.materials) + container_cost(v.images) + container_cost(v.model_slots) +
            v.inspection_json.capacity();
        for (const auto &material : v.materials) {
            if (material.native_fields) {
                bytes +=
                    material.native_fields->fields_json.capacity() + container_cost(material.native_fields->bindings);
            }
            bytes += container_cost(material.payload.bytes) + material.inspection_json.capacity() +
                material.texture_slots.capacity() * 512;
        }
        for (const auto &image : v.images) {
            bytes += image_cost(image.description) + container_cost(image.payload.bytes);
        }
        return bytes;
    }
    inline std::uint64_t receipt_cost(const asset::SourceReceipt &v) {
        return 1024 +
            (v.components.capacity() + v.membership.capacity() + v.dependencies.capacity() +
                v.label_baseline.capacity()) *
            512;
    }
    inline std::uint64_t content_cost(const asset::SourceRecord &v) {
        return sizeof(v) + receipt_cost(v) + (v.script_graph ? v.script_graph->bytes : 0) +
            container_cost(v.record.bytes) +
            (v.record.fields.capacity() + v.record.dependencies.capacity() + v.record.diagnostics.capacity()) * 512;
    }
    inline std::uint64_t content_cost(const asset::SourceImage &v) {
        return sizeof(v) + receipt_cost(v) + image_cost(v.image);
    }
    inline std::uint64_t content_cost(const asset::SourceModel &v) {
        auto bytes = sizeof(v) + receipt_cost(v) + container_cost(v.model.meshes) +
            v.model.material_keys.capacity() * 512 + container_cost(v.model.payload.bytes);
        for (const auto &mesh : v.model.meshes) {
            bytes += mesh_cost(mesh);
        }
        bytes += property_cost(v.model.source_properties);
        if (v.model.skeleton) {
            bytes += property_cost(v.model.skeleton->source_properties);
            for (const auto &bone : v.model.skeleton->bones) {
                bytes += property_cost(bone.source_properties);
            }
            bytes += v.model.skeleton->bones.capacity() * 512 + container_cost(v.model.skeleton->payload.bytes);
        }
        if (v.appearance) {
            bytes += appearance_cost(*v.appearance);
        }
        return bytes;
    }
    inline std::uint64_t content_cost(const asset::SourceScene &v) {
        auto bytes = sizeof(v) + receipt_cost(v) +
            v.scene.meshes.size() * (sizeof(asset::MeshData) + sizeof(std::shared_ptr<const asset::MeshData>)) +
            container_cost(v.scene.instances) + container_cost(v.scene.model_instances) +
            v.scene.models.capacity() * 512 + v.scene.material_keys.capacity() * 512;
        for (const auto &mesh : v.scene.meshes) {
            bytes += mesh_cost(mesh);
        }
        for (const auto &model : v.scene.models) {
            bytes += container_cost(model.lods);
            for (const auto &lod : model.lods) {
                bytes += container_cost(lod.meshes);
            }
        }
        if (v.appearance) {
            bytes += appearance_cost(*v.appearance);
        }
        return bytes;
    }
    inline std::uint64_t content_cost(const asset::SourceMaterial &v) {
        return sizeof(v) + receipt_cost(v) + appearance_cost(v.appearance);
    }
    template<class T> std::uint64_t curve_cost(const T &v) {
        if constexpr (requires {
                          v.frames;
                          v.values;
                      }) {
            return container_cost(v.frames) + container_cost(v.values);
        } else if constexpr (requires { v.track; }) {
            return curve_cost(v.track);
        } else {
            return 0;
        }
    }
    inline std::uint64_t content_cost(const asset::SourceAnimation &v) {
        const auto &a = v.data.animation;
        auto bytes = sizeof(v) + receipt_cost(v) + container_cost(a.payload.bytes) +
            (a.bone_identifiers.capacity() + a.identifiers.capacity() + a.events.capacity()) * 512 +
            container_cost(a.curves);
        for (const auto &curve : a.curves) {
            bytes += std::visit([](const auto &track) {
                return curve_cost(track);
            }, curve.rotation);
            bytes += std::visit([](const auto &track) {
                return curve_cost(track);
            }, curve.translation);
        }
        if (a.track_block) {
            bytes += container_cost(a.track_block->entries);
            for (const auto &entry : a.track_block->entries) {
                bytes += std::visit([](const auto &track) {
                    return curve_cost(track);
                }, entry);
            }
        }
        return bytes;
    }
    inline std::uint64_t content_cost(const asset::SourceAudio &v) {
        auto bytes = sizeof(v) + receipt_cost(v);
        if (const auto *decoded = std::get_if<asset::AudioDecoded>(&v.data)) {
            bytes += container_cost(decoded->audio.samples);
        }
        return bytes;
    }
}
