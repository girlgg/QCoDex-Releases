#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/io/file_lock.hpp>
#include <qcodex/io/writable_file.hpp>
#include <qcodex/source/context.hpp>
#include <qcodex/export/generic_data.hpp>
#include <qcodex/export/exporter.hpp>
#include <qcodex/serialization/json.hpp>
#include <set>
#include <qcodex/io/error.hpp>
#include <type_traits>
#include <map>

namespace qcodex::exporting::detail {
    /// @brief 已登记产物的收据；metadata 是所属编码器完整生成的 JSON，不解释其私有字段。
    struct ArtifactRecord {
        std::uint64_t bytes = 0;
        glz::raw_json metadata{"null"};
        std::string path, role, sha256;
    };
    struct ManifestWriteOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr ManifestWriteOptions() {
            prettify = true;
        }
    };
    template<class Function>
        requires std::is_void_v<std::invoke_result_t<Function, std::error_code &>>
    bool file_system(Function call, diagnostics::Failure &failure) {
        std::error_code error;
        call(error);
        if (error) {
            failure = {"export_io", io::error_message(error), diagnostics::FailureKind::error, error};
            return false;
        }
        return true;
    }
    template<class Function>
        requires(!std::is_void_v<std::invoke_result_t<Function, std::error_code &>>)
    bool file_system(
        Function call, std::invoke_result_t<Function, std::error_code &> &output, diagnostics::Failure &failure) {
        std::error_code error;
        auto value = call(error);
        if (error) {
            failure = {"export_io", io::error_message(error), diagnostics::FailureKind::error, error};
            return false;
        }
        output = std::move(value);
        return true;
    }

    diagnostics::Failure invalid(localization::Text);
    /// @brief 将导出器的已知记录编码为完整且 UTF-8 有效的 JSON，成功才发布文本。
    template<auto Options = serialization::JsonWriteOptions{}, class T>
    bool encode_json_record(const T &value, std::string &output, diagnostics::Failure &failure) {
        std::string text;
        if (const auto error = glz::write<Options>(value, text); error) {
            failure = {"invalid_export", glz::format_error(error, text)};
            return false;
        }
        if (const auto error = glz::validate_json(text); error) {
            failure = {"invalid_export", glz::format_error(error, text)};
            return false;
        }
        output = std::move(text);
        return true;
    }
    bool resolve(const std::filesystem::path &,
        std::filesystem::path &operation_output,
        diagnostics::Failure &operation_failure);
    bool reject_link(const std::filesystem::path &, diagnostics::Failure &operation_failure);
    bool protect(const source::SourceContext &,
        const std::filesystem::path &source,
        const std::filesystem::path &output,
        diagnostics::Failure &operation_failure);
    bool safe_name(std::string_view, std::string &operation_output, diagnostics::Failure &operation_failure);
    bool random_id(std::string &operation_output, diagnostics::Failure &operation_failure);
    class NewFile final {
    public:
        static bool open(
            std::filesystem::path, std::unique_ptr<NewFile> &operation_output, diagnostics::Failure &operation_failure);
        ~NewFile();
        NewFile(const NewFile &) = delete;
        bool write(std::string_view, diagnostics::Failure &operation_failure);
        bool sync(diagnostics::Failure &operation_failure);
        bool close(diagnostics::Failure &operation_failure);
        const std::filesystem::path &path() const {
            return file_path;
        }

    private:
        NewFile() = default;
        std::filesystem::path file_path;
        io::WritableFile file;
        std::uint64_t offset = 0;
    };
    class TemporaryFile final {
    public:
        static bool create(std::filesystem::path parent,
            std::string_view suffix,
            std::unique_ptr<TemporaryFile> &operation_output,
            diagnostics::Failure &operation_failure);
        ~TemporaryFile();
        std::filesystem::path path;

    private:
        TemporaryFile() = default;
    };
    /** @brief 事务层解析的命名和已有文件决定；未跳过时 destination 是产物根目录。 */
    struct OutputTarget {
        std::filesystem::path destination, primary;
        std::string stem;
        bool skipped = false;
    };
    /// @brief 统一目录 / 主文件 / 编号 LOD 冲突策略；调用者负责覆盖整个执行的目标锁。
    bool select_target(const ExecuteRequest &, const ExporterInfo &, OutputTarget &, diagnostics::Failure &);
    /// @brief 对实际输出根加跨进程锁，覆盖目标选择、依赖登记和提交；来源与渲染共用此边界。
    bool lock_output(const std::filesystem::path &, io::FileLock &, diagnostics::Failure &, std::stop_token);
    /** @brief 一项导出的命名、依赖收据、暂存文件与多文件发布事务。
     * @note 调用者持有输出根锁。登记前编码器须关闭文件；发布前核验持有的 lease。
     * @note 首次提交移动后不响应取消；移动失败恢复本次替换，恢复失败保留暂存并报告位置。
     */
    class Transaction final : public ExportOutput {
    public:
        static bool create(std::filesystem::path staging,
            std::filesystem::path destination,
            std::string stem,
            std::unique_ptr<Transaction> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            bool connected = false);
        ~Transaction();
        /// @brief 按来源枚举上次确认的本机块。缓存丢失或卷不支持硬链接时重建。
        bool begin_blocks(std::string_view source, diagnostics::Failure &);
        /// @brief 预留相对路径，命中时硬链接已验证的块。调用方仍通过 record 登记并持有 lease。
        bool block(const std::filesystem::path &,
            std::string key,
            std::filesystem::path &,
            bool &reused,
            diagnostics::Failure &);
        /// @brief 工程入口已经包含块清单，沿用文件事务的完整性检查，不额外构造离线清单。
        bool validate_blocks(diagnostics::Failure &failure) {
            std::string unused;
            return prepare_manifest(unused, failure);
        }
        bool live() const {
            return connected;
        }
        /// @brief 在接收器确认就绪后复核来源。发送提交后只按实际回执报告结果。
        bool deliver_live(
            std::string_view, ProjectReceipt &, diagnostics::Failure &, const std::function<bool()> &recheck);
        bool primary(std::string_view extension,
            std::filesystem::path &operation_output,
            diagnostics::Failure &operation_failure,
            std::string_view suffix = {}) const;
        bool primary_output(std::filesystem::path &operation_output, diagnostics::Failure &operation_failure) const;
        bool unique(const std::filesystem::path &,
            std::filesystem::path &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool dependency_path(const std::filesystem::path &,
            std::filesystem::path &operation_output,
            diagnostics::Failure &operation_failure);
        bool reserve(const std::filesystem::path &,
            std::filesystem::path &operation_output,
            diagnostics::Failure &operation_failure) override;
        bool record(const std::filesystem::path &,
            std::string_view role,
            diagnostics::Failure &operation_failure,
            std::string metadata_json = "null") override;
        /// @brief 借用已登记文件的收据，供工程入口文件引用。下次登记前有效。
        std::span<const ArtifactRecord> recorded_files() const {
            return artifacts;
        }
        /// @brief 将所属编码器的已知元数据记录直接编码，再交给普通登记入口核验与记录。
        template<class Metadata>
            requires(!std::is_convertible_v<const Metadata &, std::string_view>)
        bool record(const std::filesystem::path &path,
            std::string_view role,
            diagnostics::Failure &failure,
            const Metadata &metadata) {
            std::string text;
            if (!encode_json_record(metadata, text, failure)) {
                return false;
            }
            return record(path, role, failure, std::move(text));
        }
        /// @brief 将格式拥有的已知头部与事务产物收据直接合写，全部核验成功才发布清单。
        template<class Header> bool manifest(const Header &header, diagnostics::Failure &failure) {
            std::string destination_text;
            if (!prepare_manifest(destination_text, failure)) {
                return false;
            }
            const auto details = glz::obj{"artifacts", this->artifacts, "destination", destination_text};
            std::string text;
            if (!encode_json_record<ManifestWriteOptions{}>(glz::merge{header, details}, text, failure)) {
                return false;
            }
            return publish_manifest(text, failure);
        }
        bool publish(bool overwrite, std::filesystem::path &operation_output, diagnostics::Failure &operation_failure);

    private:
        Transaction() = default;
        bool connected = false;
        std::filesystem::path cache_directory;
        std::map<std::string, std::filesystem::path> cached;
        std::map<std::filesystem::path, std::string> block_keys;
        std::set<std::filesystem::path> reused_paths;
        void retain_blocks(ProjectReceipt &);
        std::filesystem::path root, parent, destination;
        std::string stem;
        std::stop_token stop;
        std::map<std::filesystem::path, bool> reserved;
        std::vector<ArtifactRecord> artifacts;
        /** @brief 编码关闭后建立强只读 lease；仅在该句柄持续拒绝写入时复用摘要。 */
        struct ObservedArtifact {
            ArtifactRecord record;
            std::shared_ptr<io::ReadOnlyFile> lease;
        };
        std::map<std::filesystem::path, ObservedArtifact> observations;
        bool observe_artifact(const std::filesystem::path &,
            const std::filesystem::path &,
            std::string_view,
            glz::raw_json,
            ArtifactRecord &,
            diagnostics::Failure &,
            std::stop_token);
        bool prepare_manifest(std::string &destination_text, diagnostics::Failure &failure);
        bool publish_manifest(std::string_view text, diagnostics::Failure &failure);
    };
} // namespace qcodex::exporting::detail
