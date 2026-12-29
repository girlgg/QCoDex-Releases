#pragma once
#include <qcodex/preview/session.hpp>
#include <qcodex/materials/compiler.hpp>

namespace qcodex::desktop {
    /** @brief 查看真实提供方数据与渲染声明。共享快照由预览会话提供。 */
    class Inspection final {
    public:
        using OpenAsset = std::function<void(const asset::AssetRef &, const source::SourceContext *, bool)>;
        using OpenProgram = std::function<void(const materials::ProgramKey &)>;
        explicit Inspection(const materials::Compiler &, OpenAsset, OpenProgram);
        void show_asset(const asset::AssetRef &, const source::SourceContext * = nullptr, bool original = false) const;
        void show_program(const materials::ProgramKey &, std::string focus = {}, std::string phase = {}) const;
        /// @brief 一个实际变体的只读源码文档。索引只保留当前阶段的行边界。
        struct ProgramView {
            materials::ProgramKey key;
            std::shared_ptr<const materials::MaterialProgram> program;
            materials::Source original, declaration;
            diagnostics::Failure failure;
            std::vector<std::size_t> offsets;
            std::array<char, 192> find{};
            int page = 0, indexed = -1, selected = -1;
        };
        void draw_material(
            const preview::Snapshot &, std::string_view language, std::optional<std::uint32_t> material = {}) const;
        void draw_programs(std::string_view language);
        void draw_program_source(ProgramView &, std::string_view language);

    private:
        const materials::Compiler &compiler;
        OpenAsset open_asset;
        OpenProgram open_program;
        mutable std::map<materials::ProgramKey, std::pair<std::string, std::string>> focus_requests;
        std::optional<std::vector<materials::ProgramDescription>> programs;
        std::array<char, 256> search{};
    };
}
