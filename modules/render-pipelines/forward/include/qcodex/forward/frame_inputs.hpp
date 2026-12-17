#pragma once
#include <qcodex/render/scene_source.hpp>
#include <qcodex/render/pass_renderer.hpp>
namespace qcodex::render::frame_inputs {
    template<class T> std::vector<std::byte> bytes(std::span<const T> values) {
        const auto data = std::as_bytes(values);
        return {data.begin(), data.end()};
    }
    template<class T> std::vector<std::byte> bytes(const T &value) {
        return bytes(std::span<const T>(&value, 1));
    }
    /// @brief 将拥有初始值的帧缓冲加入计划，默认只读。
    inline void buffer(
        PassPlan &plan, std::string id, VkBufferUsageFlags usage, std::vector<std::byte> data, bool immutable = true) {
        const auto size = data.size();
        plan.resources.push_back({std::move(id), PassBuffer{size, usage, std::move(data)}, immutable});
    }
    /// @brief 为现有着色入口保留源文本。
    inline PassSource source(FrameShader stage, std::string name) {
        return {std::move(name), std::make_shared<const std::string>(frame_shader_source(stage))};
    }
}
