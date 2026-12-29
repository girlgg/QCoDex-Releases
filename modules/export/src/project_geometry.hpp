#pragma once
#include <qcodex/asset/model.hpp>
#include <string_view>
namespace qcodex::exporting::detail {
    /// @brief 按工程附件约定依次提交网格各通道，供模型和地图编码及摘要复用。
    template<typename Emit> bool emit_project_mesh(const asset::MeshData &mesh, const Emit &emit) {
        const auto count = [&](std::size_t size) {
            const std::uint64_t length = size;
            return emit({reinterpret_cast<const char *>(&length), sizeof(length)});
        };
        const auto array = [&](const auto &items) {
            return count(items.size()) &&
                (items.empty() ||
                    emit({reinterpret_cast<const char *>(items.data()), items.size() * sizeof(items.front())}));
        };
        const auto layers = [&](const auto &channels) {
            if (!count(channels.size())) {
                return false;
            }
            for (const auto &channel : channels) {
                if (!array(channel)) {
                    return false;
                }
            }
            return true;
        };

        return array(mesh.positions) && array(mesh.faces()) && (mesh.normals ? array(*mesh.normals) : count(0)) &&
            (mesh.tangents ? array(*mesh.tangents) : count(0)) && layers(mesh.texture_coordinates()) &&
            layers(mesh.vertex_colors());
    }
}
