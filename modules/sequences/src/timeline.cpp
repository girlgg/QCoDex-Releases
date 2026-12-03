#include <qcodex/sequences/timeline.hpp>
#include <qcodex/animation/animation.hpp>
#include <limits>

namespace qcodex::sequence {
    bool active(const sequence::Clip &clip, float time) {
        return !clip.muted && time >= clip.start && time < clip.start + clip.duration;
    }

    float weight_at(const sequence::Clip &clip, float time) {
        return weight_at(clip.weight_keys, time - clip.start, clip.weight);
    }

    float weight_at(std::span<const WeightKey> keys, float time, float fallback) {
        if (keys.empty()) {
            return fallback;
        }
        const auto upper =
            std::upper_bound(keys.begin(), keys.end(), time, [](float t, const auto &key) {
            return t < key.time;
        });
        if (upper == keys.begin()) {
            return upper->value;
        }
        const auto &a = *(upper - 1);
        if (upper == keys.end()) {
            return a.value;
        }
        return a.value + (upper->value - a.value) * (time - a.time) / (upper->time - a.time);
    }

    float source_seconds(const sequence::Clip &clip, float time, float total) {
        const auto seconds = clip.source_in + (std::max)(time - clip.start, 0.f) * clip.speed;
        if (clip.looping && total > 0) {
            auto value = std::fmod(seconds, total);
            if (value < 0) {
                value += total;
            }
            return value;
        }
        return (std::clamp)(seconds, 0.f, (std::max)(0.f, total));
    }

    std::optional<EventPlacement> place_event(const Clip &clip, double source_time, double source_duration) {
        if (!std::isfinite(source_time) || !std::isfinite(source_duration) || source_time < 0 ||
            source_time > source_duration || clip.speed <= 0 || clip.event_sample) {
            return {};
        }
        const double source_end = clip.source_in + double(clip.duration) * clip.speed;
        const double period = clip.looping && source_duration > 0 ? source_duration / clip.speed : 0;
        const auto tolerance = 2 * std::numeric_limits<float>::epsilon() * std::max(1., source_end);
        const double distance = clip.source_in - source_time;
        const double cycles =
            period > 0 && distance > tolerance ? std::ceil((distance - tolerance) / source_duration) : 0;
        const double occurrence = source_time + cycles * source_duration;
        if (occurrence < clip.source_in - tolerance || occurrence > source_end + tolerance) {
            return {};
        }
        const auto offset = std::clamp((occurrence - clip.source_in) / clip.speed, 0., double(clip.duration));
        return EventPlacement{clip.start + offset, period, double(clip.start) + clip.duration};
    }

    float duration(const sequence::Project &project) {
        float value = project.camera_keys.empty() ? -1.f : project.camera_keys.back().time;
        for (const auto &clip : project.clips) {
            value = (std::max)(value, clip.start + clip.duration);
        }
        for (const auto &object : project.objects) {
            if (!object.placement_keys.empty()) {
                value = (std::max)(value, object.placement_keys.back().time);
            }
        }
        if (value < 0) {
            return 5;
        }
        return (std::max)(value, .001f);
    }
    asset::Vec3 placement_offset_at(std::span<const PlacementKey> keys, float time) {
        if (keys.empty()) {
            return {};
        }
        const auto upper = std::ranges::upper_bound(keys, time, {}, &PlacementKey::time);
        if (upper == keys.begin()) {
            return keys.front().offset;
        }
        const auto &lower = *(upper - 1);
        if (upper == keys.end()) {
            return lower.offset;
        }
        const float fraction = (time - lower.time) / (upper->time - lower.time);
        asset::Vec3 offset{};
        for (std::size_t axis = 0; axis < offset.size(); ++axis) {
            offset[axis] = std::lerp(lower.offset[axis], upper->offset[axis], fraction);
        }
        return offset;
    }
    std::optional<CameraKey> camera_at(std::span<const CameraKey> keys, float time) {
        if (keys.empty()) {
            return {};
        }
        const auto upper = std::ranges::upper_bound(keys, time, {}, &CameraKey::time);
        if (upper == keys.begin()) {
            return keys.front();
        }
        const auto &lower = *(upper - 1);
        if (upper == keys.end()) {
            return lower;
        }
        const auto fraction = (time - lower.time) / (upper->time - lower.time);
        const auto dot = std::inner_product(lower.rotation.begin(), lower.rotation.end(), upper->rotation.begin(), 0.f);
        CameraKey result{time};
        for (std::size_t n = 0; n < result.position.size(); ++n) {
            result.position[n] = std::lerp(lower.position[n], upper->position[n], fraction);
        }
        for (std::size_t n = 0; n < result.rotation.size(); ++n) {
            result.rotation[n] = std::lerp(lower.rotation[n], dot < 0 ? -upper->rotation[n] : upper->rotation[n], fraction);
        }
        result.rotation = animation::normalize_rotation(result.rotation);
        return result;
    }
}
