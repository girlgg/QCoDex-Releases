#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/source/context.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/serialization/json.hpp>
#include <ostream>
namespace qcodex::cli {
    /** @brief 来源 JSON 的拥有型呈现；安装包装与每个真实格式成员显式区分。 */
    struct SourceContextPresentation {
        struct Identity {
            std::string provider, game, build;
        };
        Identity identity;
        std::string adapter_revision, input, dependency_root, asset_root;
        std::string scope = "physical";
        std::vector<SourceContextPresentation> members, ancestor_sources, shared_sources;
    };
    bool present_source_context(const source::SourceContext &, SourceContextPresentation &, diagnostics::Failure &);
    /// @brief CLI 的固定诊断呈现值，消息按原有英文输出约定渲染。
    struct DiagnosticPresentation {
        std::string code, message;
    };
    template<class Diagnostic> DiagnosticPresentation diagnostic_record(const Diagnostic &value) {
        return {std::string(value.code), localization::render(value.message, "en")};
    }
    /// @brief 准备完整 UTF-8 JSON；紧凑输出也移除已编码子文档的结构换行，保持原有单行协议。
    template<auto Options = serialization::JsonWriteOptions{}, class T>
    bool encode_json(const T &value, std::string &output, diagnostics::Failure &failure) {
        std::string text;
        if (const auto error = glz::write<Options>(value, text)) {
            failure = {"invalid_output", glz::format_error(error, text)};
            return false;
        }
        if (!io::valid_utf8(text)) {
            failure = {"invalid_output", "Command JSON is not valid UTF-8"};
            return false;
        }
        if (const auto error = glz::validate_json(text)) {
            failure = {"invalid_output", glz::format_error(error, text)};
            return false;
        }
        if constexpr (!Options.prettify) {
            std::string compact;
            if (const auto error = glz::minify_json(text, compact)) {
                failure = {"invalid_output", glz::format_error(error, text)};
                return false;
            }
            text = std::move(compact);
        }
        output = std::move(text);
        return true;
    }
    /// @brief 在模块已编码的证据边界核验完整 JSON，不把正文重建为中间 DOM。
    inline bool validated_json(std::string_view text, glz::raw_json &output, diagnostics::Failure &failure) {
        if (!io::valid_utf8(text)) {
            failure = {"invalid_output", "Command JSON is not valid UTF-8"};
            return false;
        }
        if (const auto error = glz::validate_json(text)) {
            failure = {"invalid_output", glz::format_error(error, text)};
            return false;
        }
        output.str = text;
        return true;
    }
    /// @brief 先生成完整且 UTF-8 有效的 JSON，再写入终端；序列化失败不输出部分记录。
    template<auto Options = serialization::JsonWriteOptions{}, class T>
    bool write_json(std::ostream &output, const T &value, diagnostics::Failure &failure) {
        std::string text;
        if (!encode_json<Options>(value, text, failure)) {
            return false;
        }
        output << text << '\n';
        if (!output.good()) {
            failure = {"io_error", "Could not write command output"};
            return false;
        }
        return true;
    }
    /// @brief 统一处理终端流异常；JSON 编码通过普通状态报告失败。
    template<class Work> bool output_result(std::ostream &output, diagnostics::Failure &failure, Work &&work) {
        try {
            if (!work(failure)) {
                return false;
            }
        } catch (const std::ios_base::failure &error) {
            failure = diagnostics::Failure{"io_error", error.what()};
            return false;
        }
        if (!output.good()) {
            failure = diagnostics::Failure{"io_error", "Could not write command output"};
            return false;
        }
        return true;
    }
} // namespace qcodex::cli
