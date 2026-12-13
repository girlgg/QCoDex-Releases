#pragma once

#include <qcodex/asset_readers/iw_fastfile/model_reads.hpp>
#include <qcodex/asset_readers/iw_fastfile/native_data.hpp>
#include <qcodex/asset/source.hpp>
#include <deque>
#include <format>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 已有语义依据的字段名和编码。尺寸、数组数量与递归关系取自本次提供方读取。
    struct ModelDataLayout {
        std::span<const SourceWord> root, lod, skeletal;
        std::size_t materials, lods, skeletal_slot, parents, identifiers, rotations, translations, base_mat;
        std::uint32_t material_kind, surface_kind;
        std::size_t identifier_width;
        std::optional<std::size_t> material_weights;
        bool base_mat_factor;
        std::optional<std::size_t> physics_slot, collision_dependencies;
        std::span<const SourceWord> collision, collision_dependency;
        std::span<const SourceWord> base_mat_words;
        std::size_t material_offset = 0;
    };

    /// @brief 从实际记录的原生读取访问构造字段树。未解释的范围保留原字节。
    template<class Reader, class Reference> struct ModelData {
        enum class Row {
            root,
            lod,
            skeleton,
            material,
            parent,
            identifier,
            rotation,
            translation,
            base_mat,
            weight,
            collision,
            collision_dependency,
            other
        };

        const ModelDataLayout &layout;
        const Reference &reference;
        std::shared_ptr<const asset::ISourceLease> lease;
        std::stop_token stop;

        bool project(const Reader &reader,
            std::span<const std::uint8_t> raw,
            Row row,
            asset::DataValue &output,
            diagnostics::Failure &failure) const {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            using Kind = ModelFieldRead::Kind;
            if (row == Row::material) {
                if (layout.material_offset == 0 && raw.size() == sizeof(std::uint64_t)) {
                    return reference(reader, layout.material_offset, raw, layout.material_kind, output, failure);
                }
                row = Row::other;
            }
            const auto observed = reader.source.model_reads(reader.base, raw.size());
            if (row == Row::root && observed.empty()) {
                failure = {"input_missing", "The native reader did not publish XModel field observations"};
                return false;
            }
            const auto declared = words(reader, row);
            std::vector<SourceWord> fields(declared.begin(), declared.end());
            std::deque<std::string> names;
            std::size_t end = 0;
            for (const auto &[offset, read] : observed) {
                if (offset < end || std::ranges::any_of(declared, [&](const auto &field) {
                    return field.offset < offset + read.width && offset < field.offset + field.width;
                })) {
                    continue;
                }
                names.push_back(std::format("field_{:02x}", offset));
                const char *encoding = read.kind == Kind::asset ? "asset token"
                    : read.kind == Kind::array                  ? "array token"
                    : read.width == 1                           ? (read.signed_scalar ? "i8" : "u8")
                    : read.width == 2                           ? (read.signed_scalar ? "i16 LE" : "u16 LE")
                    : read.width == 4                           ? (read.signed_scalar ? "i32 LE" : "u32 LE")
                                                                : "u64 LE";
                fields.push_back({names.back(),
                    offset,
                    read.width,
                    encoding,
                    read.kind != Kind::scalar,
                    false,
                    read.kind == Kind::scalar});
                end = offset + read.width;
            }
            std::ranges::sort(fields, {}, &SourceWord::offset);
            auto result = reader.fields(raw, fields);
            for (auto &field : result) {
                if (std::holds_alternative<asset::DataRawRange>(field.data.value)) {
                    continue;
                }
                const auto offset = *field.data.encoding->offset;
                const auto found =
                    std::ranges::lower_bound(observed, offset, {}, &std::pair<std::size_t, ModelFieldRead>::first);
                if (found == observed.end() || found->first != offset ||
                    found->second.width != field.data.encoding->size()) {
                    continue;
                }
                const auto &read = found->second;
                if (read.kind == Kind::array) {
                    if (!sequence(reader, field.data, read, child(row, offset), failure)) {
                        return false;
                    }
                } else if (read.kind == Kind::asset) {
                    const auto original = field.data.encoding;
                    if (!reference(reader, offset, original->bytes, read.asset_kind, field.data, failure)) {
                        return false;
                    }
                    field.data.encoding = original;
                }
            }
            output.value = std::move(result);
            return true;
        }

        std::span<const SourceWord> words(const Reader &reader, Row row) const {
            if constexpr (requires { reader.source.model_words(reader.base); }) {
                if (row == Row::other) {
                    return reader.source.model_words(reader.base);
                }
            }
            static constexpr SourceWord parent[] = {{"parent_delta", 0, 2, "u16 LE"}};
            static constexpr SourceWord id32[] = {{"identifier", 0, 4, "u32 LE", true}};
            static constexpr SourceWord id64[] = {{"identifier", 0, 8, "u64 LE", true}};
            static constexpr SourceWord rotation[] = {{"component_0", 0, 2, "i16 LE"},
                {"component_1", 2, 2, "i16 LE"},
                {"component_2", 4, 2, "i16 LE"},
                {"component_3", 6, 2, "i16 LE"}};
            static constexpr SourceWord translation[] = {
                {"component_0", 0, 4, "f32 LE"}, {"component_1", 4, 4, "f32 LE"}, {"component_2", 8, 4, "f32 LE"}};
            // 原生骨架读取器的 4 分量参考旋转和 3 分量参考平移保留盘面浮点值。
            static constexpr SourceWord base_mat[] = {{"rotation_0", 0, 4, "f32 LE"},
                {"rotation_1", 4, 4, "f32 LE"},
                {"rotation_2", 8, 4, "f32 LE"},
                {"rotation_3", 12, 4, "f32 LE"},
                {"translation_0", 16, 4, "f32 LE"},
                {"translation_1", 20, 4, "f32 LE"},
                {"translation_2", 24, 4, "f32 LE"},
                {"rotation_factor", 28, 4, "f32 LE"}};
            static constexpr SourceWord weight[] = {{"weight", 0, 4, "f32 LE", false, false, true}};
            switch (row) {
            case Row::root:
                return layout.root;
            case Row::lod:
                return layout.lod;
            case Row::skeleton:
                return layout.skeletal;
            case Row::parent:
                return parent;
            case Row::identifier:
                return layout.identifier_width == 4 ? id32 : id64;
            case Row::rotation:
                return rotation;
            case Row::translation:
                return translation;
            case Row::base_mat:
                if (!layout.base_mat_words.empty()) {
                    return layout.base_mat_words;
                }
                return std::span(base_mat).first(
                    layout.base_mat_factor ? std::size(base_mat) : std::size(base_mat) - 1);
            case Row::weight:
                return weight;
            case Row::collision:
                return layout.collision;
            case Row::collision_dependency:
                return layout.collision_dependency;
            default:
                return {};
            }
        }

        Row child(Row row, std::size_t offset) const {
            if (row == Row::root) {
                if (offset == layout.materials) {
                    return Row::material;
                }
                if (offset == layout.lods) {
                    return Row::lod;
                }
                if (offset == layout.skeletal_slot) {
                    return Row::skeleton;
                }
                if (layout.material_weights == offset) {
                    return Row::weight;
                }
                if (layout.physics_slot == offset) {
                    return Row::collision;
                }
            } else if (row == Row::skeleton) {
                if (offset == layout.parents) {
                    return Row::parent;
                }
                if (offset == layout.identifiers) {
                    return Row::identifier;
                }
                if (offset == layout.rotations) {
                    return Row::rotation;
                }
                if (offset == layout.translations) {
                    return Row::translation;
                }
                if (offset == layout.base_mat) {
                    return Row::base_mat;
                }
            } else if (row == Row::collision && layout.collision_dependencies == offset) {
                return Row::collision_dependency;
            }
            return Row::other;
        }

        bool sequence(const Reader &reader,
            asset::DataValue &slot,
            const ModelFieldRead &read,
            Row row,
            diagnostics::Failure &failure) const {
            using asset::DataValue;
            if (read.stride && read.count > std::numeric_limits<std::size_t>::max() / read.stride) {
                failure = {"invalid_content", "Native model field extent overflows"};
                return false;
            }
            const auto size = read.count * read.stride;
            decltype(std::optional{reader.base}) bound;
            if (!reader.target(slot, size, bound, failure)) {
                return false;
            }
            if (!bound) {
                return true;
            }
            if (!read.stride) {
                slot.state = asset::DataFieldState::unbound_reference;
                return true;
            }

            const Reader child_reader{reader.source, *bound};
            const auto publish_child = [&](DataValue data, const char *name) {
                slot.summary = asset::DataSymbol{data_word(slot.encoding->bytes), {}};
                slot.value = DataValue::Object{{name,
                    std::move(data),
                    std::string_view(name) == "Original byte range" ? "ui.DataPreview.original_byte_range" : ""}};
                slot.navigation_field = 0;
            };
            if (row == Row::other && size && words(child_reader, row).empty() &&
                reader.source.model_reads(*bound, size).empty()) {
                asset::DataEncoding encoding{
                    0, std::format("{} B × {}", read.stride, read.count), {}, reader.source.position(*bound)};
                decltype(encoding.read_page) read_page;
                diagnostics::Failure issue;
                if (!reader.source.open_original(*bound, size, read_page, issue)) {
                    slot.state = asset::DataFieldState::read_failed;
                    slot.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                    return true;
                }
                encoding.deferred_size = size;
                encoding.read_page = [verified = lease, read_page = std::move(read_page)](std::size_t offset,
                                         std::span<std::uint8_t> bytes,
                                         diagnostics::Failure &failure) {
                    return verified->verify(failure) && read_page(offset, bytes, failure);
                };
                DataValue data{asset::DataRawRange{size}, std::make_shared<asset::DataEncoding>(std::move(encoding))};
                data.state = asset::DataFieldState::unknown_bytes;
                publish_child(std::move(data), "Original byte range");
                return true;
            }

            if (read.count == 1 && (row == Row::skeleton || slot.encoding->format == "record token")) {
                std::vector<std::uint8_t> bytes(read.stride);
                DataValue data;
                if (!child_reader.read(0, bytes, failure) || !project(child_reader, bytes, row, data, failure)) {
                    return false;
                }
                const auto *name = row == Row::skeleton ? "Skeleton" : "Record";
                publish_child(
                    located(with_encoding(std::move(data), 0, "native record", bytes), reader.source.position(*bound)),
                    name);
                return true;
            }
            return reader.array(slot,
                read.count,
                read.stride,
                stop,
                failure,
                [&](const Reader &element, auto wire, DataValue &data, diagnostics::Failure &issue) {
                return project(element, wire, row, data, issue);
            });
        }
    };

    template<class Reader, class Reference>
    bool project_model_data(const Reader &reader,
        std::span<const std::uint8_t> raw,
        const ModelDataLayout &layout,
        const Reference &reference,
        std::shared_ptr<const asset::ISourceLease> lease,
        asset::DataValue &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using Project = ModelData<Reader, Reference>;
        return Project{layout, reference, std::move(lease), stop}.project(
            reader, raw, Project::Row::root, output, failure);
    }
}
