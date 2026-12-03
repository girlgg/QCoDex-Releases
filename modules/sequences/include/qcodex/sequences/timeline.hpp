#pragma once
#include <qcodex/sequence/project.hpp>
#include <span>
namespace qcodex::sequence {
    /**
     * @brief 按序列 clip 的时间区间判断是否在 time 秒处活动。
     */
    bool active(const sequence::Clip &, float time);
    /** @brief 在工程 time 秒采样片段权重；存在关键帧时由关键帧覆盖默认属性。 */
    float weight_at(const sequence::Clip &, float time);
    /** @brief 采样按时间排序的权重键，秒单位与传入 time 相同；空键返回 fallback。 */
    float weight_at(std::span<const WeightKey> keys, float time, float fallback);
    /** @brief 将工程秒坐标映射至原始来源秒坐标，按片段的速度及循环策略处理。 */
    float source_seconds(const sequence::Clip &, float time, float source_duration);
    /** @brief 片段范围内源事件的第一次出现、重复周期和片段终点，单位均为工程秒。 */
    struct EventPlacement {
        double first, period, end;
    };
    std::optional<EventPlacement> place_event(const Clip &, double source_time, double source_duration);
    /** @brief 编辑工程时长（秒）：空工程为 5 秒，非空工程至少 0.001 秒。 */
    float duration(const sequence::Project &);
    /** @brief 采样对象平移偏移，空曲线返回零，曲线两端保持最近关键帧。 */
    asset::Vec3 placement_offset_at(std::span<const PlacementKey>, float time);
    /** @brief 采样可选相机轨道，轨道两端保持最近关键帧。 */
    std::optional<CameraKey> camera_at(std::span<const CameraKey>, float time);
}
