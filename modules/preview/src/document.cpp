#include <type_traits>
#include <qcodex/localization/message.hpp>
#include <qcodex/measurement/scope.hpp>
#include "document_codec.hpp"
#include <qcodex/preview/document.hpp>
#include <qcodex/preview/service.hpp>
#include <set>

namespace qcodex::preview {
    namespace {
        constexpr std::array<std::uint8_t, 8> magic = {'Q', 'C', 'P', 'V', 'D', 'O', 'C', 0};
        constexpr std::uint32_t version = document_format_version, endian_tag = 0x01020304;
        class DocumentLease final : public asset::ISourceLease {
        public:
            explicit DocumentLease(std::shared_ptr<const io::ReadOnlyFile> file) : file(std::move(file)) {}
            bool verify(diagnostics::Failure &operation_failure) const override {
                if (diagnostics::Failure result_failure; !this->file->verify(result_failure)) {
                    auto error = result_failure;
                    if (error.code == "source_changed") {
                        error.message = localization::message("message.document.preview_document_changed_while_in_use");
                    }
                    operation_failure = error;
                    return false;
                }
                return true;
            }

        private:
            std::shared_ptr<const io::ReadOnlyFile> file;
        };
        struct Validation {
            std::stop_token stop;
            std::set<const asset::SourceModel *> models;
            std::set<const composition::ModelDocument *> documents;
            bool appearance(const asset::AppearanceData &value, diagnostics::Failure &operation_failure) {
                for (const auto &binding : value.model_slots) {
                    if (binding.material && *binding.material >= value.materials.size()) {
                        operation_failure = document_detail::invalid(qcodex::localization::message(
                            "message.document.preview_document_material_reference_is_out_of_range"));
                        return false;
                    }
                }
                for (const auto &material : value.materials) {
                    for (const auto &binding : material.texture_slots) {
                        if (binding.image && *binding.image >= value.images.size()) {
                            operation_failure = document_detail::invalid(qcodex::localization::message(
                                "message.document.preview_document_image_reference_is_out_of_range"));
                            return false;
                        }
                    }
                }
                return true;
            }
            bool model(const asset::SourceModel &value, diagnostics::Failure &operation_failure) {
                if (!models.insert(&value).second) {
                    return true;
                }
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!value.model.validate(operation_failure)) {
                    return false;
                }

                if (value.identity != value.asset.identity) {
                    operation_failure = document_detail::invalid(qcodex::localization::message(
                        "message.document.preview_model_identity_differs_from_its_asset"));
                    return false;
                }
                if (value.appearance) {
                    if (!appearance(*value.appearance, operation_failure)) {
                        return false;
                    }

                    if (value.native_export) {
                        if (!value.native_export->validate(value.model, *value.appearance, operation_failure)) {
                            return false;
                        }
                    }
                }
                return true;
            }
            bool document(const composition::ModelDocument &value, diagnostics::Failure &operation_failure) {
                if (!documents.insert(&value).second) {
                    return true;
                }
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!composition::validate_source(value.selection, operation_failure)) {
                    return false;
                }

                if (value.parts.empty()) {
                    operation_failure = document_detail::invalid(
                        qcodex::localization::message("message.document.preview_composition_has_no_parts"));
                    return false;
                }
                if (value.skeleton) {
                    if (!value.skeleton->validate(operation_failure)) {
                        return false;
                    }
                }
                for (const auto &part : value.parts) {
                    if (part.receipt()->identity != value.identity) {
                        operation_failure = document_detail::invalid(qcodex::localization::message(
                            "message.document.preview_composition_part_identity_differs"));
                        return false;
                    }
                    if (!part.validate(operation_failure)) {
                        return false;
                    }

                    if (!part.reference.validate(operation_failure)) {
                        return false;
                    }

                    if (part.source) {
                        if (!model(*part.source, operation_failure)) {
                            return false;
                        }
                    } else if (part.preview->appearance) {
                        if (!appearance(*part.preview->appearance, operation_failure)) {
                            return false;
                        }
                    }
                    if (part.placement_error && !part.bone_map.empty()) {
                        operation_failure =
                            document_detail::invalid("Unplaced composition part has a published bone mapping");
                        return false;
                    }
                    if (std::ranges::any_of(part.bone_map, [&](auto bone) {
                        return !value.skeleton || bone >= value.skeleton->bones.size();
                    })) {
                        operation_failure = document_detail::invalid(qcodex::localization::message(
                            "message.document.preview_composition_bone_map_is_out_of_range"));
                        return false;
                    }
                }
                for (const auto &scope : value.scopes) {
                    if (std::ranges::any_of(scope.bones, [&](auto bone) {
                        return !value.skeleton || bone >= value.skeleton->bones.size();
                    })) {
                        operation_failure = document_detail::invalid(qcodex::localization::message(
                            "message.document.preview_composition_scope_is_out_of_range"));
                        return false;
                    }
                }
                return true;
            }
            bool snapshot(const Snapshot &value, diagnostics::Failure &operation_failure) {
                if (!verify_source(value.source, operation_failure)) {
                    return false;
                }

                if (!std::visit([&](const auto &source) -> bool {
                    using T = typename std::decay_t<decltype(source)>::element_type;
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    if constexpr (std::is_same_v<T, const asset::SourceModel>) {
                        if (!model(*source, operation_failure)) {
                            return false;
                        }
                    } else if constexpr (std::is_same_v<T, const asset::SourceGeometryPreview>) {
                        if (!source->validate(operation_failure)) {
                            return false;
                        }

                        if (source->appearance) {
                            if (!appearance(*source->appearance, operation_failure)) {
                                return false;
                            }
                        }
                    } else if constexpr (std::is_same_v<T, const asset::SourceScene>) {
                        if (!source->scene.validate(operation_failure)) {
                            return false;
                        }

                        if (source->appearance) {
                            if (!appearance(*source->appearance, operation_failure)) {
                                return false;
                            }
                        }
                    } else if constexpr (std::is_same_v<T, const asset::SourceMaterial>) {
                        if (!appearance(source->appearance, operation_failure)) {
                            return false;
                        }

                        if (source->material >= source->appearance.materials.size()) {
                            operation_failure = document_detail::invalid(
                                qcodex::localization::message("message.source.preview_material_index_is_out_of_range"));
                            return false;
                        }
                    } else if constexpr (std::is_same_v<T, const asset::SourceAnimation>) {
                        if (!source->data.validate(operation_failure)) {
                            return false;
                        }
                    } else if constexpr (std::is_same_v<T, const asset::SourceAudio>) {
                        if (!asset::validate_audio(source->data, operation_failure)) {
                            return false;
                        }
                    } else if constexpr (std::is_same_v<T, const composition::ModelDocument>) {
                        if (!document(*source, operation_failure)) {
                            return false;
                        }
                    } else if constexpr (std::is_same_v<T, const sequence::Scene>) {
                        if (!source->skeleton.bones.empty()) {
                            if (!source->skeleton.validate(operation_failure)) {
                                return false;
                            }
                        }
                        for (const auto &entry : source->sources) {
                            if (!entry.model) {
                                operation_failure = document_detail::invalid(qcodex::localization::message(
                                    "message.document.preview_scene_has_no_model_source"));
                                return false;
                            }
                            if (!document(*entry.model, operation_failure)) {
                                return false;
                            }
                        }
                        for (const auto &rig : source->objects) {
                            if (rig.source >= source->sources.size()) {
                                operation_failure = document_detail::invalid(qcodex::localization::message(
                                    "message.document.preview_scene_source_index_is_out_of_range"));
                                return false;
                            }
                            const auto size = source->skeleton.bones.size();
                            if ((rig.root && *rig.root >= size) || (rig.mount_bone && *rig.mount_bone >= size) ||
                                std::ranges::any_of(rig.bones,
                                    [&](auto b) {
                                return b >= size;
                            }) ||
                                std::ranges::any_of(rig.bone_map, [&](auto b) {
                                return b >= size;
                            })) {
                                operation_failure = document_detail::invalid(qcodex::localization::message(
                                    "message.document.preview_scene_bone_map_is_out_of_range"));
                                return false;
                            }
                        }
                    }
                    return true;
                }, value.source)) {
                    return false;
                }

                return std::visit([&](const auto &origin) -> bool {
                    using O = std::decay_t<decltype(origin)>;
                    if constexpr (std::is_same_v<O, AssetOrigin>) {
                        if (!std::visit([&](const auto &source) -> bool {
                            if constexpr (requires { source->asset; }) {
                                if (source->asset != origin.asset || source->identity != origin.asset.identity) {
                                    operation_failure = document_detail::invalid(qcodex::localization::message(
                                        "message.document.preview_document_asset_origin_differs_from_its_source"));
                                    return false;
                                }
                            } else {
                                operation_failure = document_detail::invalid(qcodex::localization::message(
                                    "message.document.native_preview_origin_has_a_derived_source"));
                                return false;
                            }
                            return true;
                        }, value.source)) {
                            return false;
                        }

                    } else if constexpr (std::is_same_v<O, CompositionOrigin>) {
                        const auto *source =
                            std::get_if<std::shared_ptr<const composition::ModelDocument>>(&value.source);
                        if (!source) {
                            operation_failure = document_detail::invalid(qcodex::localization::message(
                                "message.document.preview_composition_origin_has_a_different_source"));
                            return false;
                        }
                        const auto expected = composition_origin(origin.registration, **source);
                        if (expected.identity != origin.identity || expected.selection != origin.selection ||
                            expected.inputs != origin.inputs) {
                            operation_failure = document_detail::invalid(qcodex::localization::message(
                                "message.document.preview_composition_origin_differs_from_its_source"));
                            return false;
                        }
                    } else {
                        if (!origin.snapshot.validate(operation_failure)) {
                            return false;
                        }

                        const auto *source = std::get_if<std::shared_ptr<const sequence::Scene>>(&value.source);
                        if (!source || origin.snapshot.identity != origin.identity ||
                            origin.snapshot.resource_id != origin.registration ||
                            (*source)->sources.size() != origin.snapshot.objects.size()) {
                            operation_failure = document_detail::invalid(qcodex::localization::message(
                                "message.document.preview_editor_origin_differs_from_its_scene"));
                            return false;
                        }
                        for (std::size_t n = 0; n < (*source)->sources.size(); ++n) {
                            const auto &entry = (*source)->sources[n];
                            const auto &object = origin.snapshot.objects[n];
                            if (entry.id != object.id || entry.model->selection != object.source ||
                                entry.model->identity != origin.identity) {
                                operation_failure = document_detail::invalid(qcodex::localization::message(
                                    "message.document.preview_editor_object_differs_from_its_model_source"));
                                return false;
                            }
                        }
                    }
                    return true;
                }, value.request.origin);
            }
        };
    } // namespace
    bool save_document(const std::filesystem::path &path,
        const Snapshot &snapshot,
        DocumentInfo &info,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!Validation{stop}.snapshot(snapshot, failure)) {
            return false;
        }
        if (snapshot.view_id == "builtin.view.data") {
            failure = {"unsupported_document", "Structured data previews cannot yet be saved as preview documents"};
            return false;
        }
        DocumentInfo prepared;
        if (!io::publish_new_atomically(
                path, [&](const io::StreamWriter &output, diagnostics::Failure &stream_failure) {
            document_detail::Encoder writer(output, stop);
            if (!writer.initialize(stream_failure) || !writer(stream_failure, magic, version, endian_tag, snapshot)) {
                return false;
            }
            std::pair<std::uint64_t, std::string> summary;
            if (!writer.finish(summary, stream_failure)) {
                return false;
            }
            prepared.bytes = summary.first;
            prepared.sha256 = std::move(summary.second);
            return true;
        }, failure, stop, [&](diagnostics::Failure &publication_failure) {
            return verify_source(snapshot.source, publication_failure);
        })) {
            return false;
        }
        info = std::move(prepared);
        return true;
    }
    bool read_document(
        const std::filesystem::path &path, Document &document, diagnostics::Failure &failure, std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Preview::ReadDocument);
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        io::ReadOnlyFile opened;
        if (!io::ReadOnlyFile::open(path, opened, failure)) {
            return false;
        }
        auto file = std::make_shared<const io::ReadOnlyFile>(std::move(opened));
        auto lease = std::make_shared<const DocumentLease>(file);
        std::uint32_t format = 0;
        const auto read = [&](bool legacy_map_layout, diagnostics::Failure &operation_failure) {
            document_detail::Decoder reader(*file, lease, stop);
            if (!reader.initialize(operation_failure)) {
                return false;
            }
            std::array<std::uint8_t, 8> signature{};
            std::uint32_t order = 0;
            if (!reader(operation_failure, signature, format, order)) {
                return false;
            }
            if (signature != magic) {
                operation_failure =
                    document_detail::invalid(localization::message("message.document.not_a_qcodex_preview_document"));
                return false;
            }
            if (format < 11 || format > version || order != endian_tag) {
                operation_failure = diagnostics::Failure{"document_version_unsupported",
                    localization::message("message.document.preview_document_version_or_byte_order_is_unsupported")};
                return false;
            }
            reader.document_version = format;
            reader.legacy_map_layout = legacy_map_layout;
            auto value = std::make_shared<Snapshot>();
            if (!reader(operation_failure, *value)) {
                return false;
            }
            std::pair<std::uint64_t, std::string> summary;
            if (!reader.finish(summary, operation_failure) || !Validation{stop}.snapshot(*value, operation_failure)) {
                return false;
            }

            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            document = {std::move(value), {format, summary.first, std::move(summary.second)}};
            return true;
        };
        if (read(false, failure)) {
            return true;
        }
        if (document_detail::Decoder::has_overlapping_layouts(format) && failure.code == "document_invalid") {
            diagnostics::Failure map_failure;
            if (read(true, map_failure)) {
                failure = {};
                return true;
            }
            if (map_failure.code != "document_invalid") {
                failure = std::move(map_failure);
            }
        }
        if (failure.code == "source_changed") {
            failure.message = localization::message("message.document.preview_document_changed_while_reading");
        }
        return false;
    }
} // namespace qcodex::preview
