#include <qcodex/localization/message.hpp>
#include "index.hpp"
#include "source_state.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
namespace qcodex::asset_readers::ff24::native::serialization {
    bool index(Reader &reader,
        const Directory &directory,
        Index &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const std::function<void(std::size_t, std::size_t)> &progress) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        QCODEX_MEASURE_SCOPE(Ff24::ReadSourceFields);
        QCODEX_MEASURE_COUNT(Ff24::SourceFieldPreparations, 1);
        SourceState source_state(reader, directory, cancel, false, false);
        if (!source_state.initialize(directory, operation_failure)) {
            return false;
        }

        Index result;
        result.assets.resize(directory.entries.size());
        bool names_complete = true;
        std::vector<std::size_t> pending_names;
        std::optional<Diagnostic> projection_diagnostic;
        const auto collect_asset = [&](std::size_t ordinal, diagnostics::Failure &failure) {
            if (projection_diagnostic) {
                return true;
            }
            Asset candidate;
            if (!source_state.key(ordinal, directory, candidate.key, failure) ||
                !source_state.origin(ordinal, directory, candidate.origin, failure)) {
                if (failure.kind == diagnostics::FailureKind::cancelled) {
                    return false;
                }
                projection_diagnostic = Diagnostic{failure.code, failure.message, ordinal, 0};
                return true;
            }
            candidate.walked = true;
            result.assets[ordinal] = std::move(candidate);
            auto &asset = result.assets[ordinal];
            if (!source_state.direct_name(ordinal, directory, asset.direct_name, failure)) {
                if (failure.kind == diagnostics::FailureKind::cancelled) {
                    return false;
                }
                pending_names.push_back(ordinal);
            }
            return true;
        };
        std::size_t completed = 0;
        if (diagnostics::Failure walked_failure; ![&]() -> bool {
            for (std::size_t n = 0; n < directory.entries.size(); ++n) {
                if ((cancel).stop_requested()) {
                    walked_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::uint64_t at;
                if (!address(15, directory.table_virtual + n * 16, at, walked_failure)) {
                    return false;
                }
                if (!source_state.read_entry(at, walked_failure)) {
                    return false;
                }

                if (!source_state.close_scope(directory.entries[n], at, walked_failure)) {
                    return false;
                }
                // 在当前块仍可复用时取得目录字段；稳定头继续服务后续别名与控制字段读取。
                if (!collect_asset(n, walked_failure)) {
                    return false;
                }

                completed = n + 1;
                if (progress && (!(completed % 256) || completed == directory.entries.size())) {
                    progress(completed, directory.entries.size());
                }
            }
            return source_state.close_size(walked_failure);
        }()) {
            const auto &error = walked_failure;
            if (error.kind == diagnostics::FailureKind::cancelled) {
                operation_failure = diagnostics::Failure(error);
                return false;
            }
            result.diagnostic = Diagnostic{error.code, error.message, completed, source_state.physical()};
        }
        result.consumed = source_state.physical();
        QCODEX_MEASURE_COUNT(Ff24::AdvancedBodyBytes, result.consumed - directory.body_offset);
        if (projection_diagnostic) {
            projection_diagnostic->consumed = result.consumed;
            result.diagnostic = std::move(projection_diagnostic);
        }
        // 别名指向的名称可能在后续项才可读；保留原先全遍历后的读取机会。
        for (const auto ordinal : pending_names) {
            if (cancel.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            diagnostics::Failure name_failure;
            if (!source_state.direct_name(ordinal, directory, result.assets[ordinal].direct_name, name_failure)) {
                if (name_failure.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = std::move(name_failure);
                    return false;
                }
                names_complete = false;
                if (!result.name_diagnostic) {
                    result.name_diagnostic = std::move(name_failure);
                }
            }
        }
        if (!result.diagnostic && result.consumed != reader.zone_size()) {
            result.diagnostic = Diagnostic{"invalid_fastfile",
                localization::message(
                    "message.index.iw_ff24_native_traversal_did_not_consume_the_exact_effective_body"),
                completed,
                result.consumed};
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        result.names_complete = names_complete && !result.diagnostic;
        if (result.names_complete) {
            result.strings.assign(source_state.strings().begin(), source_state.strings().end());
        }
        result.workspace_bytes = source_state.retained_bytes();
        QCODEX_MEASURE_COUNT(Ff24::IndexWorkspaceBytes, result.workspace_bytes);

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native::serialization
