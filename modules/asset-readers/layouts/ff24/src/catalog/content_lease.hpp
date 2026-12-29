#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include "source_input.hpp"
#include "../native/streams.hpp"
#include <qcodex/io/error.hpp>
#include <algorithm>
namespace qcodex::asset_readers::ff24::catalog_detail {
    class ContentLease final : public asset::ISourceLease {
    public:
        std::vector<std::shared_ptr<const asset::ISourceLease>> sources;
        std::shared_ptr<const native::Streams> streams;
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> caches;
        bool relation_inputs(asset::RelationInputs &inputs) const override {
            if (streams) {
                return false;
            }
            for (const auto &file : caches) {
                inputs.files.insert(file->path());
            }
            for (const auto &source : sources) {
                if (!inputs.collect(source)) {
                    return false;
                }
            }
            return true;
        }
        bool verify(diagnostics::Failure &operation_failure) const override {
            for (const auto &source : sources) {
                if (!source->verify(operation_failure)) {
                    return false;
                }
            }
            if (streams) {
                if (!streams->verify(operation_failure)) {
                    return false;
                }
            }
            for (const auto &file : caches) {
                if (!file->verify(operation_failure)) {
                    return false;
                }
            }
            return true;
        }
    };
    inline bool source_components(
        asset::SourceReceipt &result, const asset::SourceReceipt &source, diagnostics::Failure &operation_failure) {
        for (const auto &input : source.components) {
            const auto found = std::ranges::find(result.components, input.path, &asset::SourceComponent::path);
            if (found == result.components.end()) {
                result.components.push_back(input);
            } else if (found->size != input.size || found->revision != input.revision) {
                operation_failure = diagnostics::Failure{"source_changed",
                    qcodex::localization::message(
                        "message.content-lease.iw_ff24_component_changed_within_its_request")};
                return false;
            }
        }
        return true;
    }
    inline bool stream_components(
        asset::SourceReceipt &result, const ContentLease &lease, diagnostics::Failure &operation_failure) {
        asset::SourceReceipt streams;
        if (lease.streams) {
            for (const auto &file : lease.streams->leases()) {
                streams.components.push_back(
                    {file->path(), file->opened_observation().size, file->opened_observation().revision_key()});
            }
        }
        for (const auto &file : lease.caches) {
            streams.components.push_back(
                {file->path(), file->opened_observation().size, file->opened_observation().revision_key()});
        }
        return source_components(result, streams, operation_failure);
    }
} // namespace qcodex::asset_readers::ff24::catalog_detail
