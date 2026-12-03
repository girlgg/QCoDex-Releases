#pragma once
#include <qcodex/composition/model.hpp>
#include <map>
#include <stop_token>

namespace qcodex::composition {
    /** @brief 用户配置中的一个原生模型或原生组装选择；完整引用用于重开时复核。 */
    struct ConfigurationInput {
        std::string label;
        ModelSource selection;
        std::vector<asset::AssetRef> references;
        std::optional<std::size_t> parent;
        /// @brief 可选的父骨骼原生标识。未指定时按子模型根骨骼自动匹配。
        std::optional<std::string> parent_anchor;
    };
    /** @brief 本地模型配置文档，保存来源、挂载与动画绑定选项，不保存 GPU、视口或播放时间。 */
    struct ModelConfiguration {
        std::uint32_t version = 1;
        std::string id, name, registration;
        source::FormatIdentity identity;
        std::size_t base = 0;
        std::optional<std::size_t> animation_scope;
        /// @brief 单片段的源预览默认应用目标姿态；已保存配置保留显式选项。
        asset::AnimPlaybackMode playback_mode = asset::AnimPlaybackMode::lerp_to_target;
        std::vector<ConfigurationInput> inputs;
    };
    /** @brief 一个输入的挂载结果；parent_candidates 为含同标识接点的候选模型索引，重复接点仍报告歧义。 */
    struct ConfigurationPlacement {
        std::string root_identifier, root_name;
        std::optional<std::size_t> parent;
        std::vector<std::size_t> parent_candidates;
        std::optional<asset::DataDiagnostic> issue;
        /// @brief 实际选中的父输入骨骼索引，以及能够唯一确定时的父输入部件索引。
        std::optional<std::uint32_t> parent_bone;
        std::optional<std::size_t> parent_part;
        /// @brief 完整模型中该输入的连续部件起点，仅随完整模型提供。
        std::optional<std::size_t> first_part;
    };
    /** @brief 第一人称骨架中经去歧义的双手挂点及左臂根。 */
    struct ViewmodelHandMounts {
        std::uint32_t left, right, left_branch;
    };
    /** @brief 仅在骨架中能唯一确定相机、左右武器挂点及手别时返回索引。 */
    std::optional<ViewmodelHandMounts> viewmodel_hand_mounts(const asset::SkeletonData &);
    /** @brief 成功时提供完整组装文档；任一输入失败时仅提供逐输入原因，不发布部分成功。 */
    struct ConfigurationAssembly {
        std::vector<ConfigurationPlacement> placements;
        /// @brief 已启用双持的输入在原挂载之外生成独立左手实例。
        std::map<std::size_t, ConfigurationPlacement> left_weapons;
        std::shared_ptr<const ModelDocument> model;
        /// @brief 根输入索引，仅发布完整模型时有效。
        std::size_t base = 0;
    };
    /** @brief 按显式父挂点或子模型根原生标识连接，保留部件来源及蒙皮 joint 映射。
     * @param[in] infer_base 新建配置可在连接关系只指向一个根时采用该根，已有文件保留记录的基础模型。
     * @note 同步函数。挂载失败属于 placements 的领域结果；取消、输入失效等读取失败返回 false。
     */
    bool assemble_configuration(const ModelConfiguration &,
        std::span<const std::shared_ptr<const ModelDocument>>,
        ConfigurationAssembly &,
        diagnostics::Failure &,
        std::stop_token = {},
        bool infer_base = false);
    /** @brief 编解码带版本的本地配置，完整原生引用和选择保持原值。 */
    bool encode_configuration(const ModelConfiguration &, std::string &, diagnostics::Failure &);
    bool decode_configuration(std::string_view, ModelConfiguration &, diagnostics::Failure &);
}
