#pragma once
#include <qcodex/source/provider.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <algorithm>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>
namespace qcodex::source {
    enum class ProbePhase {
        inspecting
    };
    /**
     * @brief 来源探测进度；completed/total 的具体计量由当前探测步骤定义。
     */
    struct ProbeProgress {
        ProbePhase phase = ProbePhase::inspecting;
        std::uint64_t completed = 0, total = 0;
    };
    using ProbeProgressSink = std::function<void(const ProbeProgress &)>;
    /// @brief 空附属文件缺少可用主文件；只有其目录已确认属于该提供方格式时，安装扫描才略过此诊断。
    inline constexpr char unbound_empty_companion[] = "unbound_empty_companion";
    /// @brief 已打开的物理文件观察，时间保留原始最后写入精度。
    struct ObservedFile {
        std::filesystem::path path;
        std::uint64_t size = 0;
        std::int64_t modified = 0;
        bool operator==(const ObservedFile &) const = default;
    };
    /// @brief 当格式和全部物理成员仍匹配时，查找可以继续使用的已提交目录修订。
    using IndexedRevision = std::function<bool(const FormatIdentity &,
        std::string_view adapter,
        std::string_view reader,
        std::span<const ObservedFile>,
        std::stop_token,
        std::optional<std::string> &,
        diagnostics::Failure &)>;
    /** @brief 提供方选择的只读盘面布局；只在运行时随来源上下文传递。 */
    struct FormatLayout {
        virtual ~FormatLayout() = default;
        /// @brief 已核验配置的内容修订，用于可重建的读取缓存。
        std::string revision;
    };

    /**
     * @brief 由资源格式探测建立的来源上下文，不以游戏进程、EXE 或 build 作为输入。
     */
    struct SourceContext {
        /** @brief 物理来源格式；有 members 时仅为兼容导航代表，不代表所有成员格式。
         * @note 资产分派必须按成员及完整 AssetRef 核验，不得以此字段替代聚合成员身份。
         */
        FormatIdentity identity;
        std::string adapter_revision;
        std::filesystem::path input, dependency_root, asset_root;
        /// @brief 安装浏览聚合的独立绑定来源，各成员保留自己的读取身份。
        std::vector<SourceContext> members;
        /**
         * @brief 同一安装中独立登记的上层来源，由安装聚合生成，不隐式扫描父目录。
         * @note 哪些格式可提供共享输入由提供方决定。
         */
        std::vector<SourceContext> ancestor_sources;
        /**
         * @brief 本请求的文本解释偏好，名称缓存需绑定此设置。
         * @note 不改变物理来源身份或已有 AssetRef；身份比较不包含本字段。
         */
        std::string text_encoding;
        /// @brief 文本解释来自已保存的配置，允许以该解释修订发布可重建的名称与搜索索引。
        bool text_encoding_from_settings = false;
        /// @brief Sources 本次显式发现的不可变物理清单，仅供读取器复用；不参与持久身份比较。
        std::shared_ptr<const std::vector<std::filesystem::path>> discovered_files;
        /// @brief 本次发现的实际头部输入，用于复核递归来源，不决定载荷优先级。
        std::filesystem::path probe_path;
        /**
         * @brief 同一次明确安装发现中的其他物理成员候选；提供方决定是否用于共享输入。
         * @note 仅保存平面物理身份，不递归复制成员或绑定；不授予扫描安装范围外目录的权限。
         */
        std::vector<SourceContext> shared_sources;
        /// @brief 运行时装配的目录修订查询，不参与来源身份或序列化。
        std::shared_ptr<const IndexedRevision> indexed_revision;
        /// @brief 本次来源绑定选用的布局；由所属提供方解释，不参与物理来源身份。
        std::shared_ptr<const FormatLayout> format_layout;
        /// @brief 按成员顺序返回去重的真实格式；安装查询不得用导航代表代替此集合。
        std::vector<FormatIdentity> formats() const {
            if (members.empty()) {
                return {identity};
            }
            std::vector<FormatIdentity> result;
            for (const auto &member : members) {
                for (const auto &format : member.formats()) {
                    if (std::ranges::find(result, format) == result.end()) {
                        result.push_back(format);
                    }
                }
            }
            return result;
        }
        bool operator==(const SourceContext &b) const {
            return identity == b.identity && adapter_revision == b.adapter_revision && input == b.input &&
                dependency_root == b.dependency_root && asset_root == b.asset_root && members == b.members &&
                ancestor_sources == b.ancestor_sources && shared_sources == b.shared_sources;
        }
    };
    /**
     * @brief 提供方拥有的格式探测与已登记来源校验合同。
     */
    class IFormatAdapter {
    public:
        virtual ~IFormatAdapter() = default;
        virtual FormatDescriptor descriptor() const = 0;
        /// @brief 仅按文件名筛选候选，扫描时不打开无关安装文件。
        virtual bool candidate(const std::filesystem::path &) const = 0;
        /**
         * @brief 检查输入是否属于格式；返回值为调用状态，operation_output 才是格式接受与否。
         */
        virtual bool accepts(const std::filesystem::path &,
            bool &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const = 0;
        /**
         * @brief 核验已登记 SourceContext 是否满足当前适配器的身份与路径约束。
         */
        virtual bool validate_record(const SourceContext &, diagnostics::Failure &operation_failure) const = 0;
        /// @brief 借用已核验的来源上下文选择只读运行时布局。
        virtual std::shared_ptr<const FormatLayout> layout_for(const SourceContext &) const {
            return {};
        }
        /**
         * @brief 从已提交的来源路径和输入槽 1 恢复该格式的资产根，全程只处理路径。
         * @return 格式无法从这些索引事实恢复来源范围时返回空；不证明磁盘上的输入仍然有效。
         */
        virtual std::filesystem::path indexed_asset_root(
            const std::filesystem::path &source_path, const std::filesystem::path &first_dependency) const = 0;
        /// @brief 若目录枚举足以核对全部物理输入，返回 true 并给出可选配对文件路径，空路径表示单文件。
        virtual bool discovery_inputs(const std::filesystem::path &, std::filesystem::path &) const {
            return false;
        }
        /**
         * @brief 执行一次格式识别并准备上下文；调用方不应先调用 accepts 重复识别同一输入。
         * @note unsupported_source 表示头不属于当前适配器，可继续尝试其他格式。
         * unbound_empty_companion 表示缺少空附属文件的主文件，显式探测保留该诊断。
         * 已识别后的缺失基线、IO、格式及取消保留各自诊断。成功输出仅在本次只读复核后有效。
         */
        virtual bool probe(const std::filesystem::path &,
            SourceContext &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const ProbeProgressSink &) const = 0;
    };
} // namespace qcodex::source
