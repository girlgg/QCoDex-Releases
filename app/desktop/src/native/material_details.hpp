#pragma once
#include "display_texture.hpp"
#include <qcodex/application/materials.hpp>
#include <qcodex/names/dictionary.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/materials/compiler.hpp>
#include <qcodex/preview/session.hpp>
#include <imgui.h>

namespace qcodex::desktop {
    class Inspection;

    /** @brief 独立材质和模型绑定材质共用的右栏、原生贴图选择及临时覆盖草稿。 */
    class MaterialDetails final {
    public:
        MaterialDetails(NativeDesktop &,
            std::shared_ptr<vulkan::Context>,
            jobs::TaskScope &,
            const catalog::Service &,
            std::shared_ptr<const source::SourceContext>,
            std::shared_ptr<const preview::Snapshot>,
            std::optional<std::uint32_t> bound_material,
            const materials::Compiler &);
        ~MaterialDetails();
        /// @brief 仅词库补齐的标签参与热刷新，文件内证据保持不变。
        std::optional<names::IDictionary::LookupKey> lookup;
        std::optional<std::string> display_name;
        /// @brief 返回本帧提交的完整预览覆盖；空集合表示清除所有覆盖。
        std::optional<material::Values> draw(Inspection &,
            std::string_view language,
            std::optional<std::uint32_t> model_slot,
            bool can_edit,
            bool applying,
            const diagnostics::Failure &);
        void restore(const material::Values &);

    private:
        struct ParameterRow {
            materials::Parameter declaration;
            material::Value base, value;
            bool enabled = false, supplied = false;
        };
        struct Thumbnail {
            struct Pixels {
                asset::ImageData image;
                std::shared_ptr<const asset::SourceMaterialImage> source;
            };
            jobs::Task<Pixels> work;
            std::shared_ptr<DisplayTexture> texture;
        };
        const asset::AssetRef *texture_reference(const asset::MaterialImage &) const;
        void draw_thumbnail(std::uint32_t image, ImVec2 position, float edge);
        void draw_textures(Inspection &, std::string_view language);
        bool draw_overrides(Inspection &, std::string_view language, bool can_edit);

        NativeDesktop &desktop;
        std::shared_ptr<vulkan::Context> context;
        jobs::TaskScope &jobs;
        const catalog::Service &catalog;
        std::shared_ptr<const source::SourceContext> installation;
        std::shared_ptr<const preview::Snapshot> snapshot;
        std::shared_ptr<const asset::AppearanceData> appearance;
        const asset::SourceReceipt *receipt = nullptr;
        const asset::MaterialData *material = nullptr;
        std::filesystem::path material_path;
        std::string model;
        std::optional<materials::ProgramKey> program;
        application::MaterialInspection inspection;
        diagnostics::Failure inspection_failure;
        ImGuiTextFilter filter;
        std::optional<std::uint32_t> technique;
        std::optional<std::size_t> selected_texture;
        std::map<std::uint32_t, Thumbnail> thumbnails;
        std::vector<ParameterRow> parameters;
    };
}
