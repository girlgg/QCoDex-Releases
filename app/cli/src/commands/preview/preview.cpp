#include <qcodex/localization/message.hpp>
#include "commands/preview/preview.hpp"
#include <qcodex/io/path.hpp>
#include <charconv>

namespace qcodex::cli {
    CommandLine parse_preview(std::span<const std::string_view> args) {
        CommandLine result{Command::preview, {}};
        auto &preview = result.preview();
        preview.operation = args.front() == "render" ? PreviewOperation::render
            : args.front() == "preview-capture"      ? PreviewOperation::capture
            : args.front() == "preview-compose"      ? PreviewOperation::compose
            : args.front() == "preview-read"         ? PreviewOperation::read
            : args.front() == "preview-describe"     ? PreviewOperation::describe
                                                     : PreviewOperation::list;
        if (preview.operation == PreviewOperation::describe && args.size() == 2 && !args[1].empty() &&
            !args[1].starts_with("--")) {
            preview.previewer = args[1];
            return result;
        }
        const bool accepts_animation =
            preview.operation == PreviewOperation::capture || preview.operation == PreviewOperation::render;
        bool animation_options = false;
        bool edge_set = false, window_set = false;
        for (std::size_t n = 1; n < args.size(); ++n) {
            const auto key = args[n];
            if (key == "--validation" && !preview.validation) {
                preview.validation = true;
                continue;
            }

            if (key == "--inspect-materials" && !preview.inspect_materials) {
                preview.inspect_materials = true;
                continue;
            }
            if (n + 1 >= args.size() || args[n + 1].empty()) {
                return CommandLine{
                    Command::invalid, qcodex::localization::message("message.preview.preview_option_requires_a_value")};
            }
            const auto value = args[++n];
            if (key == "--source" && result.location.empty()) {
                std::filesystem::path read_1;
                if (diagnostics::Failure read_1_input_failure; !io::decode_path(value, read_1, read_1_input_failure)) {
                    return invalid_arguments(read_1_input_failure);
                }
                result.location = std::move(read_1);
            } else if (key == "--resource" && result.resource_id.empty()) {
                result.resource_id = value;
            } else if (key == "--encoding" && preview.operation == PreviewOperation::read &&
                result.text_encoding.empty()) {
                result.text_encoding = value;
            } else if (key == "--asset" && result.asset_id.empty()) {
                result.asset_id = value;
            } else if (key == "--data-path" && preview.operation == PreviewOperation::read &&
                preview.data_path.empty() && value.starts_with("/")) {
                preview.data_path = value;
            } else if (key == "--dependency-asset" && preview.operation == PreviewOperation::read) {
                result.dependency_assets.emplace_back(value);
            } else if (key == "--previewer" && preview.previewer.empty()) {
                preview.previewer = value;
            } else if (key == "--material" && preview.material.empty()) {
                preview.material = value;
            } else if (key == "--material-program" && !preview.material_program &&
                (preview.operation == PreviewOperation::capture || preview.operation == PreviewOperation::render)) {
                preview.material_program = value;
            } else if (key == "--primitive" &&
                (preview.operation == PreviewOperation::capture || preview.operation == PreviewOperation::render)) {
                if (value != "sphere" && value != "plane") {
                    return CommandLine{Command::invalid, "Material primitive must be sphere or plane"};
                }
                preview.primitive_shape = value == "sphere" ? 1 : 2;
            } else if (preview.operation == PreviewOperation::render && key == "--frames") {
                const auto split = value.find(':');
                if (split == std::string_view::npos) {
                    return CommandLine{Command::invalid, "Frame range must be first:last"};
                }
                const auto first = value.substr(0, split), last = value.substr(split + 1);
                const auto a = std::from_chars(first.data(), first.data() + first.size(), preview.first_frame),
                           b = std::from_chars(last.data(), last.data() + last.size(), preview.last_frame);
                if (a.ec != std::errc{} || a.ptr != first.data() + first.size() || b.ec != std::errc{} ||
                    b.ptr != last.data() + last.size()) {
                    return CommandLine{Command::invalid, "Frame range must contain signed 64-bit frame numbers"};
                }
            } else if (accepts_animation && (key == "--fps" || key == "--time")) {
                animation_options = true;
                auto &number = key == "--fps" ? preview.frame_rate : preview.time_seconds;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
                    return CommandLine{Command::invalid, "Render time and frame rate must be finite numbers"};
                }
            } else if (preview.operation == PreviewOperation::render && key == "--maximum-bytes") {
                const auto parsed =
                    std::from_chars(value.data(), value.data() + value.size(), preview.maximum_render_bytes);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
                    return CommandLine{Command::invalid, "Render byte budget must be an unsigned integer"};
                }
            } else if (preview.operation == PreviewOperation::render && key == "--filename") {
                preview.render_filename = value;
            } else if (preview.operation == PreviewOperation::render && key == "--existing") {
                if (value == "error") {
                    preview.render_existing = exporting::ExistingFiles::error;
                } else if (value == "skip") {
                    preview.render_existing = exporting::ExistingFiles::skip;
                } else if (value == "overwrite") {
                    preview.render_existing = exporting::ExistingFiles::overwrite;
                } else if (value == "rename") {
                    preview.render_existing = exporting::ExistingFiles::rename;
                } else {
                    return CommandLine{
                        Command::invalid, "Existing file policy must be error, skip, overwrite or rename"};
                }
            } else if (accepts_animation && key == "--animation-document" && preview.animation_document.empty()) {
                std::filesystem::path path;
                if (diagnostics::Failure path_input_failure; !io::decode_path(value, path, path_input_failure)) {
                    return invalid_arguments(path_input_failure);
                }
                preview.animation_document = std::move(path);
            } else if (accepts_animation && key == "--animation-mode") {
                animation_options = true;
                if (value == "additive") {
                    preview.render_animation_mode = asset::AnimPlaybackMode::additive;
                } else if (value == "lerp_to_target") {
                    preview.render_animation_mode = asset::AnimPlaybackMode::lerp_to_target;
                } else if (value == "relative_rotation") {
                    preview.render_animation_mode = asset::AnimPlaybackMode::relative_rotation;
                } else {
                    return CommandLine{Command::invalid, "Unknown animation rendering mode"};
                }
            } else if (key == "--document" && preview.document.empty()) {
                std::filesystem::path read_2;
                if (diagnostics::Failure read_2_input_failure; !io::decode_path(value, read_2, read_2_input_failure)) {
                    return invalid_arguments(read_2_input_failure);
                }
                preview.document = std::move(read_2);
            } else if ((key == "--capture-settings" || key == "--render-settings") &&
                preview.capture_settings.empty()) {
                std::filesystem::path read_3;
                if (diagnostics::Failure read_3_input_failure; !io::decode_path(value, read_3, read_3_input_failure)) {
                    return invalid_arguments(read_3_input_failure);
                }
                preview.capture_settings = std::move(read_3);
            } else if (key == "--selection" && preview.selection.empty()) {
                std::filesystem::path read_4;
                if (diagnostics::Failure read_4_input_failure; !io::decode_path(value, read_4, read_4_input_failure)) {
                    return invalid_arguments(read_4_input_failure);
                }
                preview.selection = std::move(read_4);
            } else if (key == "--configuration" && preview.configuration.empty()) {
                std::filesystem::path read_5;
                if (diagnostics::Failure read_5_input_failure; !io::decode_path(value, read_5, read_5_input_failure)) {
                    return invalid_arguments(read_5_input_failure);
                }
                preview.configuration = std::move(read_5);
            } else if (key == "--output" && result.output.empty()) {
                std::filesystem::path read_6;
                if (diagnostics::Failure read_6_input_failure; !io::decode_path(value, read_6, read_6_input_failure)) {
                    return invalid_arguments(read_6_input_failure);
                }
                result.output = std::move(read_6);
            } else if ((key == "--max-edge" && !edge_set) || (key == "--window-bytes" && !window_set)) {
                std::uint32_t number = 0;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message(
                            "message.preview.preview_size_requires_an_unsigned_32_bit_integer")};
                }
                if (key == "--max-edge") {
                    preview.max_edge = number;
                    edge_set = true;
                } else {
                    preview.window_bytes = number;
                    window_set = true;
                }
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.preview.unknown_or_repeated_preview_option")};
            }
        }
        if (!result.location.empty() && !result.resource_id.empty()) {
            return CommandLine{
                Command::invalid, qcodex::localization::message("message.capabilities.choose_source_or_resource")};
        }
        const bool game = !result.location.empty() || !result.resource_id.empty();
        if (preview.operation == PreviewOperation::capture || preview.operation == PreviewOperation::render) {
            if (preview.operation == PreviewOperation::capture &&
                ((animation_options && preview.animation_document.empty()) ||
                    (!preview.animation_document.empty() && preview.document.empty()))) {
                return CommandLine{Command::invalid, "Animated capture requires --document and --animation-document"};
            }
            if ((preview.document.empty() == preview.material.empty()) ||
                (preview.material_program && preview.material.empty()) || result.output.empty() ||
                (game && preview.document.empty()) || !result.asset_id.empty() || !preview.previewer.empty() ||
                !preview.configuration.empty() || !preview.selection.empty() || edge_set || window_set ||
                preview.inspect_materials) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.preview.preview_capture_requires_document_and_output_accepts_capture_settings_and_validation")};
            }
            return result;
        }
        if (!preview.material.empty() || !preview.document.empty() || !preview.capture_settings.empty() ||
            preview.validation) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.preview.document_capture_options_require_preview_capture")};
        }
        if (preview.operation == PreviewOperation::compose) {
            if (preview.selection.empty() || game || !result.asset_id.empty() || !preview.previewer.empty() ||
                !preview.configuration.empty() || window_set) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.preview.preview_compose_requires_selection_native_game_asset_factory_settings_options_do_not_apply")};
            }
            return result;
        }
        if (!preview.selection.empty()) {
            return CommandLine{
                Command::invalid, qcodex::localization::message("message.preview.selection_requires_preview_compose")};
        }
        if (preview.operation == PreviewOperation::read) {
            if (!game || result.asset_id.empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.preview.preview_read_requires_a_game_and_asset")};
            }
        } else {
            if (!result.output.empty() || !preview.configuration.empty() || preview.inspect_materials || edge_set ||
                window_set) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.preview.read_settings_require_preview_read")};
            }
            if (preview.operation == PreviewOperation::describe) {
                if (preview.previewer.empty() || game || !result.asset_id.empty()) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.preview.preview_describe_requires_only_a_previewer_id")};
                }
            } else if (game != !result.asset_id.empty() || !preview.previewer.empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.preview.preview_list_accepts_a_game_and_asset_together_or_neither")};
            }
        }
        return result;
    }
} // namespace qcodex::cli
