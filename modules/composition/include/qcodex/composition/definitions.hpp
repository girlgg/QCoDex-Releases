#pragma once
#include <qcodex/composition/characters.hpp>
#include <qcodex/composition/weapons.hpp>

namespace qcodex::composition {
    /** @brief 一个来源的串行定义读取；持有原生准备直到来源处理结束，不能跨线程并发调用。 */
    class IDefinitionReader : public asset::ISourceDisplayNamesReader {
    public:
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
