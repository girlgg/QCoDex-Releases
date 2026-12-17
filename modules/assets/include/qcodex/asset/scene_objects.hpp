#pragma once
#include <qcodex/asset/model.hpp>
#include <algorithm>
#include <string>
#include <vector>

namespace qcodex::asset {
    /** @brief 场景内的独立放置。source 由请求方解析，变换使用共同来源单位，在局部姿态之后应用。 */
    struct SceneObject {
        std::uint64_t id = 0;
        std::string source;
        Vec3 translation{};
        Vec4 rotation{0, 0, 0, 1};
        bool visible = true;
        bool highlighted = false;
    };

    /** @brief 独立于时间轴和绘制后端的有序场景。首个来源确定坐标基准，身份由调用方分配且不复用。 */
    struct Scene {
        std::vector<SceneObject> objects;
        SceneObject *find(std::uint64_t id) {
            auto it = std::ranges::find(objects, id, &SceneObject::id);
            return it == objects.end() ? nullptr : &*it;
        }
        void erase(std::uint64_t id) {
            std::erase_if(objects, [id](const auto &object) {
                return object.id == id;
            });
        }
    };
}
