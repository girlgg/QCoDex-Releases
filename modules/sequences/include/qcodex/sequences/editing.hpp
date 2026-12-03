#pragma once
#include <qcodex/sequence/project.hpp>
#include <span>

namespace qcodex::sequence {
    /** @brief 删除对象并删除其片段、解除子对象挂载；候选工程由 EditSession::apply 统一校验并提交。 */
    void remove_object(Project &, std::uint64_t id);
    /** @brief 删除指定片段，不更改其他片段的混合次序。 */
    void remove_clip(Project &, std::uint64_t id);
    /** @brief 与同一对象相邻的片段交换原生混合次序；direction 小于零向前，否则向后。 */
    void reorder_clip(Project &, std::uint64_t id, int direction);
    /** @brief 更新对象局部平移的一个坐标分量；axis 为 0、1、2，非法轴不改变候选值。 */
    void set_object_translation(Object &, std::size_t axis, float value);
    /** @brief 设置对象绕 Z 轴旋转，angle 单位为度。 */
    void set_object_yaw(Object &, float angle);
    /** @brief 设置来源起点（秒）、速度倍率、原生混合模式或循环；提交时统一校验。 */
    void set_clip_start(Clip &, float seconds);
    void set_clip_source_in(Clip &, float seconds);
    void set_clip_speed(Clip &, float speed);
    void set_clip_mode(Clip &, asset::AnimPlaybackMode);
    void set_clip_looping(Clip &, bool looping);
    /** @brief 更新明确动画范围标识，不改片段次序或遮罩。 */
    /** @brief 移动片段，start 为工程秒坐标；负值限制到零，吸附由调用方选择。 */
    void move_clip(Clip &, float start);
    /** @brief 修改片段秒时长并移除超出范围的权重键。 */
    void resize_clip(Clip &, double duration);
    /** @brief 裁剪边缘，delta 为工程秒偏移；左裁剪同步来源时间及权重键，最短 1/300 秒。 */
    void trim_clip(Clip &, bool left, double delta);
    /** @brief 修改默认权重，已有曲线时同时更新 time 工程秒位置的键。 */
    void set_clip_weight(Clip &, float value, float time);
    /** @brief 在工程 time 秒处记录当前曲线权重，邻近 0.0001 秒的键合并。 */
    void insert_weight_key(Clip &, float time);
    /** @brief 清除权重曲线，恢复默认权重。 */
    void clear_weight_keys(Clip &);
    /** @brief 切换片段 solo 或 mute 标志；对象范围的解释由播放准备/求值维护。 */
    void toggle_clip(Clip &, bool solo);
    /** @brief 设置挂载；新挂载重置局部变换，解除时保留现有局部变换。 */
    void set_mount(Object &, std::optional<Mount>);
    /** @brief 切换明确骨骼标识；缺省遮罩先采用调用方提供的完整范围，显式空集保留。 */
    void toggle_mask_bone(Clip &, const std::string &, std::span<const std::string> scope_bones);
    /** @brief 将默认全选展开为稳定骨骼身份后切换所选项。 */
    void toggle_mask_bone(
        std::optional<std::vector<std::string>> &, const std::string &, std::span<const std::string> scope_bones);
    /** @brief 恢复缺省遮罩，区别于显式空集。 */
    void clear_bone_mask(Clip &);
} // namespace qcodex::sequence
