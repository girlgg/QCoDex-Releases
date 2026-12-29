#pragma once
#include <qcodex/composition/characters.hpp>
#include <qcodex/composition/weapons.hpp>

namespace qcodex::composition {
    /// @brief 一次枚举默认外观、变体和蓝图。保留不可用原因，取消或输入变化不发布。
    template<class Read>
    bool collect_appearance_slots(
        WeaponDefinition &result, Read read, diagnostics::Failure &failure, std::stop_token stop) {
        const auto collect = [&](const WeaponAppearance &appearance) {
            if (!appearance.preview) {
                return true;
            }
            auto &item = result.appearances.emplace_back();
            item.selection = appearance.selection;
            WeaponOptions options;
            diagnostics::Failure issue;
            if (!read(appearance, options, issue)) {
                if (stop.stop_requested() || issue.kind == diagnostics::FailureKind::cancelled ||
                    issue.code.ends_with("source_changed") || issue.system_error || issue.code.empty() ||
                    issue.code.contains("database") || issue.code.contains("sqlite") || issue.code.contains("memory")) {
                    failure = std::move(issue);
                    return false;
                }
                item.error_code = issue.code;
                item.error = std::move(issue.message);
            } else {
                item.slots = std::move(options.attachment_slots);
            }
            return true;
        };
        for (const auto &row : result.source.weapons) {
            if (row.default_appearance && !collect(*row.default_appearance)) {
                return false;
            }
            for (const auto &item : row.default_variants) {
                if (!collect(item)) {
                    return false;
                }
            }
            for (const auto &item : row.blueprints) {
                if (!collect(item)) {
                    return false;
                }
            }
        }
        return true;
    }
    /** @brief 一个来源的串行定义读取；持有原生准备直到来源处理结束，不能跨线程并发调用。 */
    class IDefinitionReader : public asset::ISourceDisplayNamesReader {
    public:
        /// @brief 切换到浏览预处理，包含皮肤名称和每个可选外观的配件。
        virtual void begin_browser() = 0;
        /// @brief 物理输入观察修订；须与目录、词库和读取器修订一起判断结果新鲜度。
        virtual std::string_view input_revision() const = 0;
        /// @brief 本来源实际共用原生准备的累计墙钟毫秒；名称与定义不得重复归因。
        virtual double preparation_ms() const = 0;
        /// @brief 固定本来源已消费的全部输入（含默认配置），不持有原生 arena；调用者释放读取者后仍须在发布前核验。
        virtual std::shared_ptr<const asset::ISourceLease> input_lease() const = 0;
        virtual bool character(const asset::AssetRef &,
            Characters &,
            diagnostics::Failure &,
            std::stop_token,
            const RosterProgressSink &) = 0;
        virtual bool weapon(const asset::AssetRef &,
            WeaponDefinition &,
            diagnostics::Failure &,
            std::stop_token,
            const RosterProgressSink &) = 0;
    };
    /** @brief 由格式提供方创建来源读取上下文；targets 必须属于同一来源及内嵌区域。 */
    class IDefinitions {
    public:
        virtual ~IDefinitions() = default;
        virtual bool supports(const source::FormatIdentity &) const = 0;
        virtual bool open(const source::SourceContext &,
            std::span<const asset::AssetRef> targets,
            std::unique_ptr<IDefinitionReader> &,
            diagnostics::Failure &,
            std::stop_token) const = 0;
    };
}
