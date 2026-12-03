#include <qcodex/sequences/editing.hpp>
#include <qcodex/sequences/timeline.hpp>
#include <numbers>

namespace qcodex::sequence {
    namespace {
        void put_weight_key(Clip &clip, float time, float value) {
            const auto local = std::clamp(time - clip.start, 0.f, clip.duration);
            std::erase_if(clip.weight_keys, [&](const auto &key) {
                return std::abs(key.time - local) <= .0001f;
            });
            clip.weight_keys.push_back({local, value});
            std::ranges::sort(clip.weight_keys, {}, &WeightKey::time);
        }
    }
    void remove_object(Project &project, std::uint64_t id) {
        std::erase_if(project.objects, [&](const auto &object) {
            return object.id == id;
        });
        std::erase_if(project.clips, [&](const auto &clip) {
            return clip.object == id;
        });
        for (auto &clip : project.clips) {
            if (clip.binding_preference && clip.binding_preference->object == id) {
                clip.binding_preference.reset();
            }
            if (clip.binding_branch && clip.binding_branch->object == id) {
                clip.binding_branch.reset();
            }
            std::erase_if(clip.bone_visibility, [&](const auto &rule) {
                return rule.object == id;
            });
        }
        for (auto &track : project.tracks) {
            if (track.object == id) {
                track.object = 0;
                if (track.bone_mask) {
                    track.bone_mask->clear();
                }
            }
        }
        for (auto &object : project.objects) {
            if (object.mount && object.mount->parent == id) {
                object.mount.reset();
            }
        }
    }
    void remove_clip(Project &project, std::uint64_t id) {
        std::erase_if(project.clips, [&](const auto &clip) {
            return clip.id == id;
        });
    }
    void reorder_clip(Project &project, std::uint64_t id, int direction) {
        const auto found = std::ranges::find(project.clips, id, &Clip::id);
        if (found == project.clips.end()) {
            return;
        }
        const auto index = static_cast<std::ptrdiff_t>(found - project.clips.begin());
        const auto step = direction < 0 ? -1 : 1;
        for (auto n = index + step; n >= 0 && n < static_cast<std::ptrdiff_t>(project.clips.size()); n += step) {
            const auto &candidate = project.clips[n];
            if (candidate.track == found->track && (found->track || candidate.object == found->object)) {
                std::swap(project.clips[index], project.clips[n]);
                return;
            }
        }
    }
    void set_object_translation(Object &object, std::size_t axis, float value) {
        if (axis < object.transform.translation.size()) {
            object.transform.translation[axis] = value;
        }
    }
    void set_object_yaw(Object &object, float angle) {
        const auto half_angle = angle * std::numbers::pi_v<float> / 360;
        object.transform.rotation = {0, 0, std::sin(half_angle), std::cos(half_angle)};
    }
    void set_clip_start(Clip &clip, float seconds) {
        clip.start = seconds;
    }
    void set_clip_source_in(Clip &clip, float seconds) {
        clip.source_in = seconds;
    }
    void set_clip_speed(Clip &clip, float speed) {
        clip.speed = speed;
    }
    void set_clip_mode(Clip &clip, asset::AnimPlaybackMode mode) {
        clip.mode = mode;
    }
    void set_clip_looping(Clip &clip, bool looping) {
        clip.looping = looping;
    }
    void move_clip(Clip &clip, float start) {
        clip.start = std::max(0.f, start);
    }
    void resize_clip(Clip &clip, double duration) {
        clip.duration = float(duration);
        std::erase_if(clip.weight_keys, [&](const auto &key) {
            return key.time > duration;
        });
    }
    void trim_clip(Clip &clip, bool left, double delta) {
        if (left) {
            delta = std::min(std::max(delta, std::max(-double(clip.start), -double(clip.source_in / clip.speed))),
                double(clip.duration - 1.f / 300));
            clip.start += float(delta);
            clip.duration -= float(delta);
            clip.source_in += float(delta) * clip.speed;
            for (auto &key : clip.weight_keys) {
                key.time -= float(delta);
            }
        } else {
            clip.duration = std::max(clip.duration + float(delta), 1.f / 300);
        }
        std::erase_if(clip.weight_keys, [&](const auto &key) {
            return key.time < 0 || key.time > clip.duration;
        });
    }
    void set_clip_weight(Clip &clip, float value, float time) {
        clip.weight = value;
        if (!clip.weight_keys.empty()) {
            put_weight_key(clip, time, value);
        }
    }
    void insert_weight_key(Clip &clip, float time) {
        put_weight_key(clip, time, weight_at(clip, time));
    }
    void clear_weight_keys(Clip &clip) {
        clip.weight_keys.clear();
    }
    void toggle_clip(Clip &clip, bool solo) {
        if (solo) {
            clip.solo = !clip.solo;
        } else {
            clip.muted = !clip.muted;
        }
    }
    void set_mount(Object &object, std::optional<Mount> mount) {
        if (mount) {
            object.transform = {};
        }
        object.mount = std::move(mount);
    }
    void toggle_mask_bone(Clip &clip, const std::string &bone, std::span<const std::string> scope_bones) {
        toggle_mask_bone(clip.bone_mask, bone, scope_bones);
    }
    void toggle_mask_bone(std::optional<std::vector<std::string>> &mask,
        const std::string &bone,
        std::span<const std::string> scope_bones) {
        if (!mask) {
            mask.emplace(scope_bones.begin(), scope_bones.end());
        }
        if (std::ranges::find(*mask, bone) == mask->end()) {
            mask->push_back(bone);
        } else {
            std::erase(*mask, bone);
        }
    }
    void clear_bone_mask(Clip &clip) {
        clip.bone_mask.reset();
    }
} // namespace qcodex::sequence
