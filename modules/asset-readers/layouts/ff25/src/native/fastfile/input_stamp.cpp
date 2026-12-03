#include <qcodex/localization/message.hpp>
#include "input_stamp.hpp"
#include <qcodex/io/fields.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/diagnostics/cancellation.hpp>

namespace qcodex::asset_readers::ff25::native::fastfile {
    namespace {
        bool append_path(io::FieldWriter &fields, const std::filesystem::path &path, diagnostics::Failure &failure) {
            std::string text;
            if (!io::encode_path(io::path_key(path), text, failure)) {
                return false;
            }
            fields.text(text);
            return true;
        }
        bool append_file(io::FieldWriter &fields, const io::ReadOnlyFile &file, diagnostics::Failure &failure) {
            if (!append_path(fields, file.path(), failure)) {
                return false;
            }
            const auto &observed = file.opened_observation();
            fields.number(observed.size);
            fields.number(static_cast<std::uint64_t>(observed.modified));
            return true;
        }
    } // namespace
    bool InputStamp::observe(const source::SourceContext &game,
        const std::filesystem::path &source,
        const SourceInputLoader &loader,
        std::shared_ptr<const InputStamp> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        auto result = std::shared_ptr<InputStamp>(new InputStamp);
        if (!loader.observe_inputs(game, source, result->physical, operation_failure, cancel)) {
            return false;
        }
        io::FieldWriter context;
        for (const auto &value : {game.identity.provider_id,
                 game.identity.family_id,
                 game.identity.format_version,
                 game.adapter_revision,
                 source_description().reader_revision}) {
            context.text(value);
        }
        for (const auto &path : {game.input, game.dependency_root, game.asset_root}) {
            if (!append_path(context, path, operation_failure)) {
                return false;
            }
        }
        result->context_key.assign(context.bytes.begin(), context.bytes.end());
        io::FieldWriter stamp;
        stamp.text("qcodex.ff25-inputs/7");
        stamp.text(result->context_key);
        if (!append_path(stamp, source, operation_failure)) {
            return false;
        }
        for (const auto &file : result->physical->files) {
            if (!append_file(stamp, *file, operation_failure)) {
                return false;
            }
            const auto &seen = file->opened_observation();
            result->input_components.push_back({file->path(), seen.size, seen.revision_key(), seen.modified});
        }
        result->stamp_key.assign(stamp.bytes.begin(), stamp.bytes.end());
        if (!result->verify(operation_failure)) {
            return false;
        }

        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool InputStamp::zone_key(const source::SourceContext &game,
        const SourceInputLoader &loader,
        const std::filesystem::path &source,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        std::shared_ptr<const PhysicalInputs> physical;
        if (!loader.observe_inputs(game, source, physical, operation_failure, cancel)) {
            return false;
        }
        io::FieldWriter stamp;
        stamp.text("qcodex.ff25-zone-inputs/2");
        stamp.text(this->context_key);
        if (!append_path(stamp, source, operation_failure)) {
            return false;
        }
        for (const auto &file : physical->files) {
            if (!append_file(stamp, *file, operation_failure)) {
                return false;
            }
        }
        operation_output.assign(stamp.bytes.begin(), stamp.bytes.end());
        return true;
    }
    bool InputStamp::verify(diagnostics::Failure &operation_failure) const {
        return physical->lease->verify(operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile
