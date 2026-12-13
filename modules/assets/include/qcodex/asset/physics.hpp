#pragma once
#include <qcodex/asset/model.hpp>

namespace qcodex::asset {
    /** @brief 参考姿态中的碰撞体。能显示的顶点保留资产相对坐标，原数值不转换。 */
    struct CollisionBody {
        std::string name, shape;
        Vec3 position{};
        Vec4 orientation{};
        std::optional<float> radius;
        std::vector<Vec3> vertices;
        std::vector<std::array<std::uint32_t, 3>> triangles;
    };

    /** @brief 两个零基刚体索引及静态约束声明。 */
    struct CollisionConstraint {
        std::string name, type;
        std::array<std::uint32_t, 2> bodies{};
        std::optional<std::array<float, 2>> angle_limits;
    };

    /** @brief 已绑定到根模型的静态碰撞数据。无模型变换时只允许独显。 */
    struct ModelPhysics {
        AssetRef source;
        std::vector<CollisionBody> bodies;
        std::vector<CollisionConstraint> constraints;
        /// @brief 列主序，从碰撞坐标到模型参考坐标；无值时尚无叠加定位依据。
        std::optional<std::array<float, 16>> model_from_physics;
        /// @brief 间接绑定时实际经过的 Ragdoll 发生项，直接引用时为空。
        std::optional<AssetRef> ragdoll;
    };
}
