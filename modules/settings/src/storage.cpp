#include "storage.hpp"
#include <qcodex/serialization/json.hpp>
#include <qcodex/io/file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <algorithm>
#include <cmath>
#include <charconv>

namespace qcodex::settings::storage {
    using serialization::IntegerField;
    using serialization::read_integer;
    /// @brief v2 使用逻辑窗口尺寸；读取 v1 时迁移其余偏好并重算默认窗口。
    struct DesktopDocument : DesktopOptions {
        std::string schema;
    };
    struct DownloadDocument : DownloadOptions {
        std::string schema;
    };
    struct SourceTextDocument : SourceTextOptions {
        std::string schema;
    };
    struct LocalizationDocument : LocalizationOptions {
        std::string schema;
    };
    struct ShaderDocument : ShaderOptions {
        std::string schema;
    };
    struct RenderingDocument {
        std::string schema, denoiser = "oidn";
        bool denoise_enabled = true;
    };
    struct WorkspaceDocument : WorkspaceOptions {
        std::string schema;
    };
    struct PanelDocument {
        int area = 0, order = 0;
        bool visible = false;
        double x = 0, y = 0, width = 0, height = 0;
    };
    struct DockDocument {
        std::string schema;
        std::vector<PanelDocument> panels;
        std::vector<int> active;
        double left = 0, right = 0, bottom = 0;
        int focused = 0;
    };
    struct LightingDocument {
        std::string schema;
        int preset = 0;
        std::vector<preview::RigOptions> rigs;
        std::optional<std::string> environment_path;
        bool panel_open = false;
    };
}

template<> struct glz::meta<qcodex::memory::Configuration> {
    using T = qcodex::memory::Configuration;
    static constexpr auto value = glz::object("gpu_budget_gib", &T::gpu_budget_gib);
    static constexpr bool requires_key(std::string_view key, bool) {
        return false;
    }
};

template<> struct glz::meta<qcodex::settings::storage::DesktopDocument> {
    using T = qcodex::settings::storage::DesktopDocument;
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "width",
        qcodex::settings::storage::IntegerField<&T::width>::value,
        "height",
        qcodex::settings::storage::IntegerField<&T::height>::value,
        "show_providers",
        &T::show_providers,
        "show_details",
        &T::show_details,
        "dark",
        &T::dark,
        "ui_scale_percent",
        glz::skip{},
        "last_source_id",
        &T::last_source_id,
        "last_source_path",
        &T::last_source_path,
        "last_browse_directory",
        &T::last_browse_directory);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "ui_scale_percent" && key != "last_source_id" && key != "last_source_path" &&
            key != "last_browse_directory";
    }
};

template<> struct glz::meta<qcodex::settings::storage::DownloadDocument> {
    using T = qcodex::settings::storage::DownloadDocument;
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "automatic_images",
        &T::automatic_images,
        "concurrency",
        qcodex::settings::storage::IntegerField<&T::concurrency>::value,
        "speed_limit_mib",
        qcodex::settings::storage::IntegerField<&T::speed_limit_mib>::value,
        "proxy_mode",
        &T::proxy_mode,
        "proxy_address",
        &T::proxy_address,
        "proxy_bypass",
        glz::skip{});
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "proxy_mode" && key != "proxy_address" && key != "proxy_bypass";
    }
};

template<> struct glz::meta<qcodex::settings::storage::SourceTextDocument> {
    using T = qcodex::settings::storage::SourceTextDocument;
    static constexpr auto value = glz::object("schema", &T::schema, "encodings", &T::encodings);
};
template<> struct glz::meta<qcodex::settings::storage::LocalizationDocument> {
    using T = qcodex::settings::storage::LocalizationDocument;
    static constexpr auto value = glz::object("schema", &T::schema, "language", &T::language);
};

template<> struct glz::meta<qcodex::settings::storage::ShaderDocument> {
    using T = qcodex::settings::storage::ShaderDocument;
    static constexpr auto value = glz::object(
        "schema", &T::schema, "parallelism", qcodex::settings::storage::IntegerField<&T::parallelism>::value);
};

template<> struct glz::meta<qcodex::settings::storage::RenderingDocument> {
    using T = qcodex::settings::storage::RenderingDocument;
    static constexpr auto value =
        glz::object("schema", &T::schema, "denoise_enabled", &T::denoise_enabled, "denoiser", &T::denoiser);
};

template<> struct glz::meta<qcodex::settings::storage::PanelDocument> {
    using T = qcodex::settings::storage::PanelDocument;
    static constexpr auto value = glz::object("area",
        qcodex::settings::storage::IntegerField<&T::area>::value,
        "order",
        qcodex::settings::storage::IntegerField<&T::order>::value,
        "visible",
        &T::visible,
        "x",
        &T::x,
        "y",
        &T::y,
        "width",
        &T::width,
        "height",
        &T::height);
};

template<> struct glz::meta<qcodex::settings::storage::DockDocument> {
    using T = qcodex::settings::storage::DockDocument;
    static constexpr auto read_active =
        [](T &document, const std::vector<glz::raw_json_view> &tokens, glz::context &context) {
        std::vector<int> active;
        active.reserve(tokens.size());
        for (const auto token : tokens) {
            int value = 0;
            if (!qcodex::settings::storage::read_integer(token, value, context)) {
                return;
            }
            active.push_back(value);
        }
        document.active = std::move(active);
    };
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "panels",
        &T::panels,
        "active",
        glz::custom<read_active, &T::active>,
        "left",
        &T::left,
        "right",
        &T::right,
        "bottom",
        &T::bottom,
        "focused",
        qcodex::settings::storage::IntegerField<&T::focused>::value);
};

template<> struct glz::meta<qcodex::settings::WorkspaceLayout> {
    using T = qcodex::settings::WorkspaceLayout;
    static constexpr auto value = glz::object("docking", &T::docking, "open_panels", &T::open_panels);
};

template<> struct glz::meta<qcodex::settings::storage::WorkspaceDocument> {
    using T = qcodex::settings::storage::WorkspaceDocument;
    static constexpr auto value = glz::object("schema", &T::schema, "active", &T::active, "layouts", &T::layouts);
};

template<> struct glz::meta<qcodex::settings::storage::LightingDocument> {
    using T = qcodex::settings::storage::LightingDocument;
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "preset",
        qcodex::settings::storage::IntegerField<&T::preset>::value,
        "rigs",
        &T::rigs,
        "environment_path",
        &T::environment_path,
        "panel_open",
        &T::panel_open);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "panel_open";
    }
};

template<> struct glz::meta<qcodex::preview::LightOptions> {
    using T = qcodex::preview::LightOptions;
    /// @brief 保留 RGB 恰为三个分量的文件合同，不让短数组继承默认白色分量。
    static constexpr auto read_color = [](T &light, const std::vector<float> &color, glz::context &context) {
        if (color.size() != light.color.size()) {
            context.error = glz::error_code::array_element_not_found;
            return;
        }
        std::ranges::copy(color, light.color.begin());
    };
    static constexpr auto value = glz::object("name",
        &T::name,
        "enabled",
        &T::enabled,
        "area",
        &T::area,
        "azimuth",
        &T::azimuth,
        "elevation",
        &T::elevation,
        "intensity",
        &T::intensity,
        "distance",
        &T::distance,
        "width",
        &T::width,
        "height",
        &T::height,
        "color",
        glz::custom<read_color, &T::color>);
};

template<> struct glz::meta<qcodex::preview::RigOptions> {
    using T = qcodex::preview::RigOptions;
    static constexpr auto value = glz::object("exposure",
        &T::exposure,
        "angle",
        &T::angle,
        "strength",
        &T::strength,
        "environment",
        &T::environment,
        "background",
        &T::background,
        "lights",
        &T::lights,
        "label",
        &T::label,
        "hdr_path",
        &T::hdr_path,
        "studio",
        &T::studio,
        "backdrop",
        &T::backdrop,
        "follow_camera",
        &T::follow_camera,
        "auto_exposure",
        &T::auto_exposure,
        "diffuse_gain",
        &T::diffuse_gain,
        "specular_gain",
        &T::specular_gain,
        "background_gain",
        &T::background_gain,
        "top",
        &T::top,
        "bottom",
        &T::bottom);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key == "lights" || key == "environment" || key == "exposure" || key == "angle" || key == "strength" ||
            key == "background";
    }
};

namespace qcodex::settings::storage {
    namespace {
        /// @brief 整份候选读取：必需键、数组长度与尾部均严格核验；未知键拒绝。
        struct ReadOptions : glz::opts {
            bool validate_trailing_whitespace = true;
            bool error_on_missing_array_elements = true;
            constexpr ReadOptions() {
                error_on_missing_keys = true;
                skip_null_members = false;
            }
        };
        struct WriteOptions : glz::opts {
            bool escape_control_characters = true;
            constexpr WriteOptions() {
                skip_null_members = false;
                prettify = true;
            }
        };
        bool invalid(std::string_view field, diagnostics::Failure &failure) {
            failure = {"invalid_configuration", "Invalid configuration field: " + std::string(field)};
            return false;
        }
        bool validate(const memory::Configuration &v, diagnostics::Failure &failure) {
            return (std::isfinite(v.gpu_budget_gib) && v.gpu_budget_gib >= 0 && v.gpu_budget_gib <= 16384) ||
                invalid("memory", failure);
        }
        bool validate(const DesktopDocument &v, diagnostics::Failure &failure) {
            return ((v.width == 0 && v.height == 0) || (v.width > 0 && v.height > 0)) ||
                invalid("window_size", failure);
        }
        bool validate(const DownloadDocument &v, diagnostics::Failure &failure) {
            return (v.concurrency >= 1 && v.concurrency <= 32 && v.speed_limit_mib <= 1048576 &&
                       (v.proxy_mode == "system" || v.proxy_mode == "direct" ||
                           (v.proxy_mode == "manual" && !v.proxy_address.empty()))) ||
                invalid("downloads", failure);
        }
        bool validate(const SourceTextDocument &value, diagnostics::Failure &failure) {
            for (const auto &[key, encoding] : value.encodings) {
                if (key.empty() || encoding.empty() || key.find('\\') != std::string::npos ||
                    key.find("..") != std::string::npos) {
                    return invalid("source-text", failure);
                }
            }
            return true;
        }
        bool validate(const LocalizationDocument &, diagnostics::Failure &) {
            return true;
        }
        bool validate(const ShaderDocument &v, diagnostics::Failure &failure) {
            return (v.parallelism >= 1 && v.parallelism <= 1024) || invalid("parallelism", failure);
        }
        bool validate(const RenderingDocument &value, diagnostics::Failure &failure) {
            return (value.denoiser == "oidn" || value.denoiser == "optix") || invalid("rendering.denoiser", failure);
        }
        bool validate(const DockDocument &v, diagnostics::Failure &failure) {
            if (v.panels.empty() || v.active.empty()) {
                return invalid("panels/active", failure);
            }
            for (const auto &p : v.panels) {
                if (p.area < 0 || std::size_t(p.area) >= v.active.size() || !std::isfinite(p.x) ||
                    !std::isfinite(p.y) || !std::isfinite(p.width) || !std::isfinite(p.height) || p.width <= 0 ||
                    p.height <= 0) {
                    return invalid("panel", failure);
                }
            }
            return (std::isfinite(v.left) && std::isfinite(v.right) && std::isfinite(v.bottom) && v.left >= 0 &&
                       v.right >= 0 && v.bottom >= 0 && v.focused >= 0 && std::size_t(v.focused) < v.panels.size()) ||
                invalid("dock", failure);
        }
        bool validate(const WorkspaceDocument &value, diagnostics::Failure &failure) {
            if (value.active.empty() || !value.layouts.contains(value.active)) {
                return invalid("workspace.active", failure);
            }
            for (const auto &[name, layout] : value.layouts) {
                if (name.empty() || name.contains('\0') || layout.docking.contains('\0') ||
                    std::ranges::any_of(layout.open_panels, [](const auto &panel) {
                    return panel.empty() || panel.contains('\0');
                })) {
                    return invalid("workspace.layouts", failure);
                }
            }
            return true;
        }
        bool validate(const LightingDocument &v, diagnostics::Failure &failure) {
            return preview::validate_lighting(preview::LightingOptions{v.rigs, v.preset}, failure);
        }
        template<class T>
        bool load(const std::filesystem::path &root,
            std::string_view name,
            std::optional<T> &output,
            diagnostics::Failure &failure) {
            const auto path = root / (std::string(name) + ".json");
            std::filesystem::file_status status;
            if (!io::query_status(path, status, failure)) {
                return false;
            }
            if (!std::filesystem::exists(status)) {
                output.reset();
                return true;
            }
            io::ReadOnlyFile file;
            if (!io::ReadOnlyFile::open(path, file, failure)) {
                return false;
            }
            std::string text;
            if (!io::load_text_utf8(file, text, failure, 4 * 1024 * 1024)) {
                return false;
            }
            T candidate;
            if (const auto error = glz::read<ReadOptions{}>(candidate, text)) {
                failure = {"invalid_configuration", std::string(name) + ": " + glz::format_error(error, text)};
                return false;
            }
            if constexpr (!std::is_same_v<T, memory::Configuration>) {
                const auto root_schema = "qcodex.config." + std::string(name);
                constexpr auto version =
                    (std::is_same_v<T, DesktopDocument> || std::is_same_v<T, LightingDocument>) ? "/2" : "/1";
                if constexpr (std::is_same_v<T, DesktopDocument>) {
                    if (candidate.schema == root_schema + "/1") {
                        candidate.width = 0;
                        candidate.height = 0;
                        candidate.schema = root_schema + version;
                    }
                }
                if constexpr (std::is_same_v<T, LightingDocument>) {
                    if (candidate.schema == root_schema + "/1" && candidate.rigs.size() == 7 && candidate.preset >= 0 &&
                        candidate.preset < 7) {
                        auto updated = preview::default_lighting();
                        for (auto &rig : candidate.rigs) {
                            rig.label =
                                "Legacy " + std::to_string(updated.rigs.size() - preview::lighting_presets.size() + 1);
                            rig.background_gain = std::min(10.f, rig.strength);
                            rig.hdr_path = candidate.environment_path.value_or("");
                            updated.rigs.push_back(std::move(rig));
                        }
                        candidate.preset += static_cast<int>(preview::lighting_presets.size());
                        candidate.rigs = std::move(updated.rigs);
                        candidate.schema = root_schema + version;
                    }
                }
                if (candidate.schema != root_schema + version) {
                    failure = {"unsupported_configuration", "Unsupported configuration format: " + std::string(name)};
                    return false;
                }
            }
            if (!validate(candidate, failure) || !file.verify(failure)) {
                return false;
            }
            output = std::move(candidate);
            return true;
        }
        template<class T>
        bool write(T document, std::string_view name, EncodedSection &output, diagnostics::Failure &failure) {
            if (!validate(document, failure)) {
                return false;
            }
            if constexpr (!std::is_same_v<T, memory::Configuration>) {
                constexpr auto version =
                    (std::is_same_v<T, DesktopDocument> || std::is_same_v<T, LightingDocument>) ? "/2" : "/1";
                document.schema = "qcodex.config." + std::string(name) + version;
            }
            std::string text;
            if (const auto error = glz::write<WriteOptions{}>(document, text)) {
                failure = {"invalid_configuration", glz::format_error(error, text)};
                return false;
            }
            text += '\n';
            output = {std::string(name), std::move(text)};
            return true;
        }
    }
    bool encode(const Section &section, EncodedSection &output, diagnostics::Failure &failure) {
        return std::visit([&](const auto &value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, memory::Configuration>) {
                return write(value, "memory", output, failure);
            } else if constexpr (std::is_same_v<T, DesktopOptions>) {
                DesktopDocument document;
                static_cast<T &>(document) = value;
                return write(std::move(document), "desktop", output, failure);
            } else if constexpr (std::is_same_v<T, DownloadOptions>) {
                DownloadDocument document;
                static_cast<T &>(document) = value;
                return write(std::move(document), "downloads", output, failure);
            } else if constexpr (std::is_same_v<T, SourceTextOptions>) {
                SourceTextDocument document;
                static_cast<SourceTextOptions &>(document) = value;
                return write(std::move(document), "source-text", output, failure);
            } else if constexpr (std::is_same_v<T, LocalizationOptions>) {
                LocalizationDocument document;
                static_cast<T &>(document) = value;
                return write(std::move(document), "localization", output, failure);
            } else if constexpr (std::is_same_v<T, ShaderOptions>) {
                ShaderDocument document;
                static_cast<T &>(document) = value;
                return write(std::move(document), "shaders", output, failure);
            } else if constexpr (std::is_same_v<T, render::DenoiseOptions>) {
                RenderingDocument document;
                document.denoise_enabled = value.enabled;
                document.denoiser = render::denoiser_name(value.kind);
                return write(std::move(document), "rendering", output, failure);
            } else if constexpr (std::is_same_v<T, DockOptions>) {
                if (value.panels.size() != value.floating.size()) {
                    return invalid("panels/floating", failure);
                }
                DockDocument document;
                document.panels.resize(value.panels.size());
                for (std::size_t n = 0; n < value.panels.size(); ++n) {
                    const auto &p = value.panels[n];
                    const auto &g = value.floating[n];
                    document.panels[n] = {p.area, p.order, p.visible, g.x, g.y, g.width, g.height};
                }
                document.active.assign(value.active.begin(), value.active.end());
                document.left = value.left;
                document.right = value.right;
                document.bottom = value.bottom;
                document.focused = value.focused;
                return write(std::move(document), "dock", output, failure);
            } else if constexpr (std::is_same_v<T, WorkspaceOptions>) {
                WorkspaceDocument document;
                static_cast<T &>(document) = value;
                return write(std::move(document), "workspace", output, failure);
            } else {
                const auto lighting = value.configuration.lighting.value_or(preview::default_lighting());
                LightingDocument document;
                document.preset = lighting.preset;
                document.rigs = lighting.rigs;
                document.environment_path = value.configuration.environment_path;
                document.panel_open = value.panel.open;
                return write(std::move(document), "lighting", output, failure);
            }
        }, section);
    }
    bool read(const std::filesystem::path &root, Snapshot &output, diagnostics::Failure &failure, LoadGroup group) {
        Snapshot result = output;
        if (group == LoadGroup::common) {
            std::optional<memory::Configuration> memory;
            if (!load(root, "memory", memory, failure)) {
                return false;
            }
            if (memory) {
                result.memory = *memory;
            }
            std::optional<DownloadDocument> downloads;
            if (!load(root, "downloads", downloads, failure)) {
                return false;
            }
            if (downloads) {
                result.downloads = std::move(static_cast<DownloadOptions &>(*downloads));
            }
            std::optional<SourceTextDocument> source_text;
            if (!load(root, "source-text", source_text, failure)) {
                return false;
            }
            if (source_text) {
                result.source_text = std::move(static_cast<SourceTextOptions &>(*source_text));
            }
            std::optional<LocalizationDocument> localization;
            if (!load(root, "localization", localization, failure)) {
                return false;
            }
            if (localization) {
                result.localization = std::move(static_cast<LocalizationOptions &>(*localization));
            }
        } else if (group == LoadGroup::shaders) {
            std::optional<RenderingDocument> rendering;
            if (!load(root, "rendering", rendering, failure)) {
                return false;
            }
            if (rendering) {
                result.rendering = {rendering->denoise_enabled,
                    rendering->denoiser == "optix" ? render::DenoiserKind::optix : render::DenoiserKind::oidn};
            }
            std::optional<ShaderDocument> shaders;
            if (!load(root, "shaders", shaders, failure)) {
                return false;
            }
            if (shaders) {
                result.shaders = std::move(static_cast<ShaderOptions &>(*shaders));
            }
        } else {
            std::optional<DesktopDocument> desktop;
            if (!load(root, "desktop", desktop, failure)) {
                return false;
            }
            if (desktop) {
                result.desktop = std::move(static_cast<DesktopOptions &>(*desktop));
            }
            std::optional<DockDocument> dock;
            if (!load(root, "dock", dock, failure)) {
                return false;
            }
            if (dock) {
                DockOptions value;
                value.panels.resize(dock->panels.size());
                value.floating.resize(dock->panels.size());
                value.active.resize(dock->active.size());
                for (std::size_t n = 0; n < dock->panels.size(); ++n) {
                    const auto &p = dock->panels[n];
                    value.panels[n] = {p.area, p.order, p.visible};
                    value.floating[n] = {p.x, p.y, p.width, p.height};
                }
                std::ranges::copy(dock->active, value.active.begin());
                value.left = dock->left;
                value.right = dock->right;
                value.bottom = dock->bottom;
                value.focused = dock->focused;
                result.dock = std::move(value);
            }
            std::optional<WorkspaceDocument> workspace;
            if (!load(root, "workspace", workspace, failure)) {
                return false;
            }
            if (workspace) {
                result.workspace = std::move(static_cast<WorkspaceOptions &>(*workspace));
            }
            std::optional<LightingDocument> lighting;
            if (!load(root, "lighting", lighting, failure)) {
                return false;
            }
            if (lighting) {
                result.lighting.configuration.lighting = preview::LightingOptions{lighting->rigs, lighting->preset};
                result.lighting.configuration.environment_path = std::move(lighting->environment_path);
                result.lighting.panel.open = lighting->panel_open;
            }
        }
        output = std::move(result);
        return true;
    }
}
