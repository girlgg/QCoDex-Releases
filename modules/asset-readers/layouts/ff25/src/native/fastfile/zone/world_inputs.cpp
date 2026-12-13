#include <qcodex/localization/message.hpp>
#include "field_arrays.hpp"
#include "../../model_record.hpp"
#include <algorithm>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    bool world_inputs_supports(std::uint32_t kind) {
        return kind == 41;
    }

    bool walk_world_inputs(Context &c, diagnostics::Failure &failure) {
        if (c.kind != 41) {
            failure = c.failure(0x1f221d0,
                0,
                "semantic_unknown",
                localization::message("message.world-inputs.world_dependency_has_no_physical_reader"));
            return false;
        }
        const auto &profile = *c.input.model_layouts;
        if (!profile.feature_failure.code.empty()) {
            failure = profile.feature_failure;
            return false;
        }
        const auto &shell = profile.features.records.at("WorldShell");
        const auto &world = *shell.child("world");
        const auto *layout = world.element;
        for (const auto &choice : profile.features.world_body_alternatives) {
            if (choice.changelist && choice.changelist != c.input.source_changelist) {
                continue;
            }
            if (std::ranges::all_of(choice.wires, [&](const auto wire) {
                return c.alternative(wire);
            })) {
                layout = choice.record;
                break;
            }
        }
        std::pair<View, bool> source;
        if (!c.read(shell.wire.size, source, failure)) {
            return false;
        }
        const auto [view, recurse] = source;
        if (!recurse) {
            return true;
        }
        c.observe_layout(view, shell.wire.words);
        return c.with_stream(shell.wire.child_stream, [&](Context &body, diagnostics::Failure &issue) {
            if (!field_arrays::field_array(body,
                    view,
                    world.offset,
                    field_arrays::Count::Fixed(*world.fixed_count),
                    layout->wire.size,
                    world.gated,
                    world.rva,
                    issue,
                    [&](Context &nested, View record, diagnostics::Failure &error) {
                return read_feature_record(nested, record, *layout, error);
            },
                    world.alignment)) {
                return false;
            }
            body.describe_field(view, world.offset, world.name);
            return true;
        }, failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
