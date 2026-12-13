#pragma once
#include <qcodex/sequences/library.hpp>
#include <qcodex/sequences/prepared_scene.hpp>
namespace qcodex::sequence {
    /** @brief 已准备动画的新增或替换；object 为零时绑定整个组装，非零时限制到指定对象。 */
    struct AnimationEdit {
        std::shared_ptr<const asset::SourceAnimation> source;
        std::string label, scope;
        std::uint64_t object = 0;
        std::optional<std::uint64_t> replace_clip;
        float start = 0;
        std::uint64_t track = 0;
    };
    /** @brief 模型或组装的新增或替换，来源类型互斥；replace_object 缺省时分配新身份。 */
    struct ModelEdit {
        std::variant<std::shared_ptr<const asset::SourceModel>, std::shared_ptr<const composition::ModelDocument>>
            source;
        composition::ModelSource selection;
        std::string label;
        std::optional<std::uint64_t> replace_object;
    };
    /**
     * @brief 编辑是否实际改变文档及其目标标识，不等同于函数调用状态。
     */
    struct SourceEditResult {
        bool changed = false;
        std::uint64_t target = 0;
    };
    /**
     * @brief 拥有单文档编辑历史、撤销重做和保存状态，独立于界面选择与面板布局。
     */
    class EditSession final {
    public:
        const std::optional<Document> &document() const {
            return current_document;
        }
        bool dirty() const {
            return is_dirty;
        }
        bool can_undo() const {
            return !undo_history.empty();
        }
        bool can_redo() const {
            return !redo_history.empty();
        }
        /** @brief 当前会话的单调修订；跨文档装入、编辑、撤销和保存更新。 */
        std::uint64_t revision() const {
            return document_revision;
        }
        /** @brief 校验并打开文档，清空历史并重建 ID 高水位；失败保留原会话。 */
        bool load(Document, diagnostics::Failure &operation_failure);
        void reset();
        /**
         * @brief 校验并应用候选工程；成功变更后统一推进 ID 高水位，历史最多 64 份。
         * @param[out] operation_output 仅成功时有效，表示文档是否改变。
         * @note 失败不改变工程、历史或身份；撤销重做不降低本次打开期间的高水位。
         */
        bool apply(Project, bool &operation_output, diagnostics::Failure &operation_failure);
        bool add(const AnimationEdit &, SourceEditResult &operation_output, diagnostics::Failure &operation_failure);
        bool add(const ModelEdit &, SourceEditResult &operation_output, diagnostics::Failure &operation_failure);
        /** @brief 分配轨道身份并通过现有文档校验发布。 */
        bool add(Track, SourceEditResult &operation_output, diagnostics::Failure &operation_failure);
        /** @brief 接受已持久改名；不更新工程保存基线或编辑历史，文档身份须匹配。 */
        bool accept_renamed(const Document &, diagnostics::Failure &operation_failure);
        bool undo(bool &operation_output, diagnostics::Failure &operation_failure);
        bool redo(bool &operation_output, diagnostics::Failure &operation_failure);
        /**
         * @brief 接受与当前文档对应的已保存结果，并更新工程值保存基线。
         * @note 不覆盖当前工程；保存期间发生的后续编辑仍为 dirty，已提交写入不因迟到取消回滚。
         */
        bool accept_saved(const Document &, diagnostics::Failure &operation_failure);

    private:
        bool restore(std::vector<Project> &from, std::vector<Project> &to, bool &operation_output);
        std::optional<Document> current_document;
        std::vector<Project> undo_history, redo_history;
        void observe_ids(const Project &);
        Project saved_project;
        bool is_dirty = false;
        std::uint64_t next_id = 1;
        std::uint64_t document_revision = 0;
    };
} // namespace qcodex::sequence
