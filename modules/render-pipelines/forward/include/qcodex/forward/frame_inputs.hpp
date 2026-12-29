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
    /// @brief 准备光型图层和方位采样器。缺少光型时绑定未被着色分支访问的空层。
    inline void light_profiles(PassPlan &plan, const std::string &prefix, const PassResource *profiles) {
        const auto profile_id = prefix + "/map-light-profiles";
        if (profiles) {
            auto profile = *profiles;
            profile.id = profile_id;
            plan.resources.push_back(std::move(profile));
        } else {
            vulkan::ImageDescription image{
                {1, 1}, VK_FORMAT_R16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
            image.array_view = true;
            plan.resources.push_back({profile_id, PassImage{image, {{0, 0, 1, std::vector<std::byte>(2)}}}, true});
        }
        VkSamplerCreateInfo profile_sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        profile_sampler.minFilter = profile_sampler.magFilter = VK_FILTER_LINEAR;
        profile_sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        profile_sampler.addressModeU = profile_sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        profile_sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        plan.resources.push_back({prefix + "/map-light-profile-sampler", profile_sampler, true});
    }
    /// @brief 为现有着色入口保留源文本。
    inline PassSource source(FrameShader stage, std::string name) {
        return {std::move(name), std::make_shared<const std::string>(frame_shader_source(stage))};
    }
}
