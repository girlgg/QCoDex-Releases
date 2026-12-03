#include <qcodex/localization/message.hpp>
// Ranges refer to physical bytes before loader rewriting; runtime and default-copy views retain explicit source edges.
#include "zone.hpp"
#include <tuple>
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool capture(const Storage &data, const Capture *&operation_output, diagnostics::Failure &operation_failure) {
            if (!data.native) {
                operation_failure = diagnostics::Failure{"initialization_defect",
                    qcodex::localization::message(
                        "message.native-provenance.native_reading_has_not_enabled_source_capture")};
                return false;
            }
            operation_output = &*data.native;
            return true;
        }
    } // namespace
    std::vector<std::pair<std::size_t, NativeSpan>> Session::native_prefix() const {
        std::vector<std::pair<std::size_t, NativeSpan>> out;
        if (this->data.native) {
            for (std::size_t i = 0; i < this->data.native->spans.size(); ++i) {
                if (!this->data.native->spans[i].asset) {
                    out.emplace_back(i, this->data.native->spans[i]);
                }
            }
        }
        return out;
    }
    bool Session::native_spans(View view,
        std::vector<std::pair<std::size_t, NativeSpan>> &operation_output,
        diagnostics::Failure &operation_failure) const {
        if (qcodex::asset_readers::ff25::native::fastfile::ByteSpan validated_bytes;
            !bytes(view, validated_bytes, operation_failure)) {
            return false;
        }
        const Capture *captured;
        if (!capture(this->data, captured, operation_failure)) {
            return false;
        }
        const auto &native = *captured;
        std::set<std::size_t> ids;
        const auto root = native.roots.find(view);
        if (root != native.roots.end()) {
            if (const auto found = native.by_asset.find(root->second); found != native.by_asset.end()) {
                ids.insert(found->second.begin(), found->second.end());
            }
        }
        if (const auto found = native.by_allocation.find(view.allocation); found != native.by_allocation.end()) {
            for (const auto id : found->second) {
                const auto &v = *native.spans[id].object;
                if (v.offset <= view.offset && v.offset + v.size >= view.offset + view.size) {
                    ids.insert(id);
                }
            }
        }
        std::vector<std::pair<std::size_t, NativeSpan>> out;
        for (const auto id : ids) {
            out.emplace_back(id, native.spans[id]);
        }
        operation_output = std::move(out);
        return true;
    }
    bool Session::native_range(View view,
        std::optional<std::pair<std::size_t, std::size_t>> &operation_output,
        diagnostics::Failure &operation_failure) const {
        if (qcodex::asset_readers::ff25::native::fastfile::ByteSpan validated_bytes;
            !bytes(view, validated_bytes, operation_failure)) {
            return false;
        }
        const Capture *captured;
        if (!capture(this->data, captured, operation_failure)) {
            return false;
        }
        const auto &native = *captured;
        for (std::size_t n = 0; n < 64; ++n) {
            if (view.owner != this->data.owner) {
                operation_output = std::optional<std::pair<std::size_t, std::size_t>>{};
                return true;
            }
            const auto alias =
                std::ranges::find_if(native.aliases.rbegin(), native.aliases.rend(), [&](const auto &item) {
                const auto &target = item.first;
                return target.owner == view.owner && target.allocation == view.allocation &&
                    target.offset < view.offset + view.size && view.offset < target.offset + target.size;
            });
            if (alias != native.aliases.rend()) {
                const auto &[target, source] = *alias;
                if (target.offset > view.offset || target.offset + target.size < view.offset + view.size) {
                    operation_output = std::optional<std::pair<std::size_t, std::size_t>>{};
                    return true;
                }
                view = {source.owner, source.allocation, source.offset + view.offset - target.offset, view.size};
                continue;
            }
            if (const auto found = native.by_allocation.find(view.allocation); found != native.by_allocation.end()) {
                for (auto at = found->second.rbegin(); at != found->second.rend(); ++at) {
                    const auto &span = native.spans[*at];
                    const auto original = *span.object;
                    if (original.offset <= view.offset && original.offset + original.size >= view.offset + view.size) {
                        operation_output = std::pair{span.start + view.offset - original.offset, view.size};
                        return true;
                    }
                }
            }
            operation_output = std::optional<std::pair<std::size_t, std::size_t>>{};
            return true;
        }
        operation_failure = diagnostics::Failure{"semantic_unknown",
            qcodex::localization::message("message.native-provenance.native_alias_chain_limit_exceeded")};
        return false;
    }
    bool Session::native_edges(
        View view, NativeEdges &operation_output, diagnostics::Failure &operation_failure) const {
        if (qcodex::asset_readers::ff25::native::fastfile::ByteSpan validated_bytes;
            !bytes(view, validated_bytes, operation_failure)) {
            return false;
        }
        const Capture *captured;
        if (!capture(this->data, captured, operation_failure)) {
            return false;
        }
        const auto &native = *captured;
        NativeEdges out;
        for (std::size_t event = 0; event < native.aliases.size(); ++event) {
            const auto &[target, source] = native.aliases[event];
            if (target.owner != view.owner || target.allocation != view.allocation) {
                continue;
            }
            const auto start = std::max(target.offset, view.offset),
                       end = std::min(target.offset + target.size, view.offset + view.size);
            if (start < end) {
                out.children.push_back({start - view.offset,
                    {source.owner, source.allocation, source.offset + start - target.offset, end - start},
                    "source_copy_event",
                    event});
            }
        }
        const BindingKey low{view.allocation, view.offset}, high{view.allocation, view.offset + view.size};
        for (auto at = this->data.bindings.lower_bound(low); at != this->data.bindings.end() && at->first < high;
            ++at) {
            const auto offset = at->first.second;
            if (offset + 8 <= view.offset + view.size) {
                for (const auto target : at->second) {
                    out.children.push_back({offset - view.offset, target, "pointer_binding", {}});
                }
            }
        }
        for (auto at = this->data.asset_references.lower_bound(low);
            at != this->data.asset_references.end() && at->first < high;
            ++at) {
            const auto offset = at->first.second;
            if (offset + 8 > view.offset + view.size) {
                continue;
            }
            out.references.emplace_back(offset - view.offset, at->second);
            if (at->second.name) {
                out.children.push_back({offset - view.offset, *at->second.name, "asset_name", {}});
            }
        }
        std::ranges::sort(out.children, [](const auto &a, const auto &b) {
            return std::tie(a.slot, a.target, a.relation, a.copy_event) <
                std::tie(b.slot, b.target, b.relation, b.copy_event);
        });
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
