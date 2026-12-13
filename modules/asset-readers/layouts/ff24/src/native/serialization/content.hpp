#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/data.hpp>
#include "../fastfile.hpp"
#include <unordered_map>
#include <functional>
#include <map>
#include <qcodex/asset_readers/iw_fastfile/model_reads.hpp>
#include <qcodex/asset_readers/iw_fastfile/observed_field.hpp>
namespace qcodex::asset_readers::ff24::native::serialization {
    /**
     * @brief 持有来源租约、稳定逻辑页及已核验引用位置；只在消费者读取字段时物化。
     * @note bytes() 同步保护惰性缓存，返回的只读 ByteSpan 在 Memory 存活期间有效。
     * offset/resolve 只解释本格式已登记的原生引用，不推断宿主地址。
     */
    struct Memory {
        std::size_t size() const {
            return starts[16] + sizes[16];
        }
        std::array<std::size_t, 17> starts{}, sizes{};
        /// @brief 当前目标模型实读的槽和标量，坐标与本 Memory 的范围一致。
        std::map<std::size_t, iw_fastfile::ModelFieldRead> model_fields;
        /// @brief 实际消费的字段，使用本 Memory 的稳定头或原逻辑流坐标。
        std::map<std::size_t, iw_fastfile::ObservedField> observed_fields;
        /// @brief 实读记录的源布局，由本 Memory 持有的来源读取器冻结。
        /// @brief 同一位置可有不同大小的嵌套记录。键由有界内存位置和记录大小组成。
        std::map<std::pair<std::size_t, std::size_t>, const iw_fastfile::RecordLayout *> observed_layouts;
        std::unordered_map<std::size_t, std::uint32_t> kinds;
        std::unordered_map<std::size_t, std::size_t> header_origins;
        std::size_t table = 0, consumed = 0;
        /// @brief 选定目录项实际消费的 BODY 半开区间。
        struct BodyRange {
            std::size_t ordinal, begin, end;
        };
        std::optional<BodyRange> selected_body_range;
        std::vector<std::string> strings;
        /// @brief FF 目录中的原序脚本字符串槽；通知保存源索引，不以已收集文本的排序替代。
        std::vector<std::optional<std::string>> scriptstrings;
        bool bytes(std::size_t at,
            std::size_t size,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure) const;
        /// @brief 借用该来源已绑定的根布局，kind 须为已登记的类型。
        const Type &root_layout(std::uint32_t kind) const;
        /// @brief 借用读取该 Memory 的脚本对象及标签布局。
        const ScriptLayouts &script_layouts() const;
        /// @brief 借用已登记的共用记录，名称须来自本格式自己的消费者。
        const StructuredRecord &configuration_record(std::string_view name) const;
        /// @brief 借用与本次原生读取一致的 RawFile 布局。
        const rawfile::Layout &rawfile_layout() const;
        /// @brief 借用与本次原生读取一致的字符串表布局。
        const string_table::Layout &string_table_layout() const;
        /// @brief 借用与本次原生读取一致的模型布局。
        const model_record::Layouts &model_layouts() const;
        /// @brief 借用与本次原生读取一致的动画布局。
        const xanim_layout::Layout &animation_layout() const;
        /// @brief 借用与本次原生读取一致的文本布局。
        const TextLayouts &text_layouts() const;
        /// @brief 借用与本次原生读取一致的声音源布局。
        const sndasset::Layout &sound_layout() const;
        /// @brief 返回固定声音表布局，生命周期由本次原生读取持有。
        const SoundTableLayouts &sound_table_layouts() const;
        /// @brief 返回物化来源使用的材质布局。
        const MaterialLayout &material_layout() const;
        /// @brief 返回与原生遍历相同的着色器记录布局。
        const ShaderLayouts &shader_layouts() const;
        /// @brief 返回与原生遍历共享的物理事件布局。
        const iw_fastfile::PhysicsEventLayouts &physics_event_layouts() const;
        /// @brief 返回物理调试字段及原生子体的来源布局。
        const iw_fastfile::PhysicsDebugLayouts &physics_debug_layouts() const;
        /// @brief 返回与原生遍历共享的碰撞资产布局。
        const iw_fastfile::PhysicsAssetLayouts &physics_asset_layouts() const;
        /// @brief 返回该原生物理库的根布局及分支次序。
        const physics_library::Layout &physics_library_layout() const;
        /// @brief 返回供绑定和原始投影共同使用的物理特效布局。
        const iw_fastfile::PhysicsFxLayouts &physics_fx_layouts() const;
        /// @brief 返回与原生遍历一致的图像布局。
        const ImageLayout &image_layout() const;
        /// @brief 从有效正文读取已登记根头的原始字节，保留逻辑物化前的引用槽原值。
        bool original_header(std::size_t at, std::span<std::uint8_t> output, diagnostics::Failure &failure) const;
        /// @brief 保留当前有效 FF 正文及从逻辑流到源字节的定位依据。
        std::shared_ptr<const asset::DataBodyView> body_view(std::optional<std::size_t> header) const;
        using OriginalRead = std::function<bool(std::size_t, std::span<std::uint8_t>, diagnostics::Failure &)>;
        /// @brief 捕获单段有界 BODY 的只读来源，调用者按页读取，offset 相对该段。
        bool open_original_payload(std::size_t at, std::size_t size, OriginalRead &, diagnostics::Failure &) const;
        /// @brief 从已绑定的逻辑流范围读取物化和重定位前的原始字节。
        bool original_payload(std::size_t at, std::span<std::uint8_t> output, diagnostics::Failure &failure) const;
        /// @brief 分窗口读取有界文本，遇零立即停止；未终止通过 terminated=false 报告给语义消费者。
        bool text(std::size_t at, std::size_t limit, std::string &, bool &terminated, diagnostics::Failure &) const;
        bool offset(
            std::uint64_t, std::size_t, std::size_t &operation_output, diagnostics::Failure &operation_failure) const;
        bool resolve(std::size_t slot,
            std::size_t size,
            std::optional<std::size_t> &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool resolve_asset(std::size_t slot,
            std::uint32_t kind,
            std::size_t size,
            std::optional<std::size_t> &operation_output,
            diagnostics::Failure &operation_failure) const;

    private:
        bool original_payload_start(std::size_t, std::size_t, std::size_t &, diagnostics::Failure &) const;
        friend class SourceState;
        struct Storage;
        std::shared_ptr<Storage> storage;
    };
    bool read(std::shared_ptr<Reader>,
        const Directory &,
        std::size_t last,
        Memory &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        std::optional<std::size_t> model_ordinal = {},
        std::optional<std::size_t> observed_ordinal = {},
        std::optional<std::size_t> range_ordinal = {});
} // namespace qcodex::asset_readers::ff24::native::serialization
