#pragma once
#include <qcodex/localization/message.hpp>
#include "content.hpp"
#include "native_capture.hpp"
#include <qcodex/asset_readers/iw_fastfile/memory.hpp>
#include <set>
#include <functional>
#include <memory>
namespace qcodex::asset_readers::ff24::native::serialization {
    struct StructuredField;
    /// @brief FF24 文件编码的共享内联、私有内联及插入式内联标记。
    inline constexpr std::uint64_t shared_inline = UINT64_MAX, private_inline = UINT64_MAX - 1,
                                   inserted_inline = UINT64_MAX - 2;
    /// @brief 本地逻辑来源坐标；仅标识流与稳定副本，不是宿主或游戏地址。
    inline constexpr std::uint64_t stream_stride = 1ull << 32, stream_base = 1ull << 48,
                                   source_stream_end = stream_base + 16 * stream_stride, heap_base = 5ull << 48;
    inline constexpr std::size_t source_range_limit = std::size_t{1} << 30;
    inline diagnostics::Failure unknown(localization::Text s) {
        return {"semantic_unknown", std::move(s)};
    }
    inline bool checked_add(
        std::uint64_t a, std::uint64_t b, std::uint64_t &operation_output, diagnostics::Failure &operation_failure) {
        if (b > UINT64_MAX - a) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                qcodex::localization::message("message.program.iw_ff24_serialization_address_size_overflows")};
            return false;
        }
        operation_output = a + b;
        return true;
    }
    inline bool address(std::size_t stream,
        std::size_t offset,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure) {
        if (stream >= 16 || offset > source_range_limit) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                qcodex::localization::message("message.program.iw_ff24_stream_address_exceeds_original_range")};
            return false;
        }
        operation_output = stream_base + stream * stream_stride + offset;
        return true;
    }
    inline bool split(std::uint64_t at,
        std::pair<std::size_t, std::size_t> &operation_output,
        diagnostics::Failure &operation_failure) {
        if (at < stream_base) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                qcodex::localization::message("message.program.invalid_iw_ff24_owned_stream_address")};
            return false;
        }
        at -= stream_base;
        const auto s = at / stream_stride, o = at % stream_stride;
        if (s >= 16 || o > source_range_limit) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                qcodex::localization::message("message.program.iw_ff24_owned_stream_address_exceeds_range")};
            return false;
        }
        operation_output = std::pair{static_cast<std::size_t>(s), static_cast<std::size_t>(o)};
        return true;
    }

    /** @brief FF24 文件解析状态：逻辑流、BODY 游标、稳定头与来源绑定。
     * @note 不拥有寄存器、运行时内存池或指令；普通结构读取直接消费已解压/补丁字节。
     */
    class SourceState {
    public:
        SourceState(Reader &, const Directory &, std::stop_token, bool capture, bool retain_payload);
        bool initialize(const Directory &, diagnostics::Failure &);
        /// @brief 在不消费BODY的长数组遍历中保留当前读取请求的取消检查。
        bool check_cancel(diagnostics::Failure &) const;
        /// @brief 该读取请求冻结的动画布局。
        const xanim_layout::Layout &animation_layout() const {
            return reader.animation_layout();
        }
        /// @brief 返回该读取会话固定的 ScriptBundle 共用声明。
        const ScriptLayouts &script_layouts() const {
            return reader.script_layouts();
        }
        /// @brief 返回与当前快照绑定的声效与视觉事件布局。
        const iw_fastfile::PhysicsEventLayouts &physics_event_layouts() const {
            return reader.physics_event_layouts();
        }
        /// @brief 返回原生遍历固定的碰撞资产声明。
        const iw_fastfile::PhysicsAssetLayouts &physics_asset_layouts() const {
            return reader.physics_asset_layouts();
        }
        /// @brief 返回此次遍历已冻结的物理调试声明。
        const iw_fastfile::PhysicsDebugLayouts &physics_debug_layouts() const {
            return reader.physics_debug_layouts();
        }
        /// @brief 返回已冻结的 TAG0 库读取声明。
        const physics_library::Layout &physics_library_layout() const {
            return reader.physics_library_layout();
        }
        /// @brief 返回此次遍历使用的物理特效布局。
        const iw_fastfile::PhysicsFxLayouts &physics_fx_layouts() const {
            return reader.physics_fx_layouts();
        }
        /// @brief 固定表与 singleton 声音结构使用本请求布局。
        const SoundTableLayouts &sound_table_layouts() const {
            return reader.sound_table_layouts();
        }
        /// @brief 返回本次遍历冻结的着色器布局。
        const ShaderLayouts &shader_layouts() const {
            return reader.shader_layouts();
        }
        /// @brief 通过真实 kind 读取目录项；目录、内容与原始字段捕获共用此入口。
        bool read_entry(std::uint64_t entry, diagnostics::Failure &);
        /// @brief 格式具有已知普通结构布局的原生 kind；未知内联布局明确拒绝。
        static bool has_asset_layout(std::uint32_t kind);
        /// @brief 在资产帧内读取固定根头及其类型字段。
        bool read_asset_record(std::uint32_t kind, std::uint64_t header, diagnostics::Failure &);
        /// @brief 按已登记的结构在资产帧内消费子体并绑定引用。
        bool read_asset_children(std::uint32_t kind, std::uint64_t header, diagnostics::Failure &);
        /// @brief 读取 rawfile 的原始存储载荷，不解释或解压其内层格式。
        bool read_rawfile(std::uint64_t header, diagnostics::Failure &);
        /// @brief 读取 netconststrings 的 CString 槽数组。
        bool read_netconststrings(std::uint64_t header, diagnostics::Failure &);
        /// @brief 保留 keyvaluepairs 原始子键并读取每行的字符串引用。
        bool read_keyvaluepairs(std::uint64_t header, diagnostics::Failure &);
        /// @brief 按图像头的实际 flag、数量和逻辑流读取三个载荷分支。
        bool read_image_record(std::uint64_t header, diagnostics::Failure &);
        /// @brief 按精确选择值读取材质的类型引用及原始数组。
        bool read_material_record(std::uint64_t header, diagnostics::Failure &);
        /// @brief 读取复合模型的固定/计数数组及递归模型槽。
        /// @brief 读取curve的40B记录及各自独立的数组和24B子描述符。
        /// @brief 读取内嵌16B分布描述符、u8计数的32B行和行内两组原始数组。
        bool read_distribution(std::uint64_t descriptor, diagnostics::Failure &);
        /// @brief 用当前来源的命名声明消费私有子记录。
        bool read_configuration_record(std::uint64_t header, std::string_view name, diagnostics::Failure &);
        /// @brief 从父槽按原生绑定方式打开一个命名记录，大小和子体顺序取自来源快照。
        bool read_configuration_reference(std::uint64_t slot,
            std::string_view name,
            std::size_t alignment_mask,
            bool presence,
            diagnostics::Failure &);
        /// @brief 读取32B通知行及8B属性数组；presence区分外层槽的真实编码，脚本索引保留原值。
        bool read_notifications(std::uint64_t slot, std::size_t count, bool presence, diagnostics::Failure &);
        /// @brief 读取8B图像槽数组，并逐槽维护 typed image 引用。
        bool read_image_array(std::uint64_t slot, std::size_t count, diagnostics::Failure &);
        /// @brief 读取父记录内16B图像描述符的u32数量和普通typed21槽数组。
        bool read_images(std::uint64_t descriptor, diagnostics::Failure &);
        /** @brief 读取16B数据引用；位置、长度及高位内联标记来自原始描述符。
         * @note 逻辑流与对齐由当前字段上下文决定；此处不解释载荷内容。
         */
        bool read_data_reference(std::uint64_t descriptor, diagnostics::Failure &);
        /** @brief 读取 DataRef 的已核验槽、标志和长度，保留当前调用方的流与对齐覆盖。 */
        bool read_data_reference(std::uint64_t slot,
            std::uint64_t flags_slot,
            std::uint64_t length_slot,
            std::uint32_t inline_mask,
            std::size_t default_alignment,
            diagnostics::Failure &);
        /// @brief 读取已在父结构内的40B打包数据描述、DataRef行及两组原始数组。
        /// @brief 读取分离位置槽和36B描述的presence字节；高位长度标记与描述+32控制流1分支。
        bool read_streamed_payload(std::uint64_t descriptor, diagnostics::Failure &);
        /// @brief 根据来源布局选择载荷长度、当前流或独立内联流，并保留零长 presence 绑定。
        bool read_streamed_payload(
            std::uint64_t slot, std::uint64_t descriptor, const StructuredField &field, diagnostics::Failure &);
        /// @brief 压入格式声明的 alignment/stream/原始第三字段；默认上下文为 {0,16,0}。
        bool push_field_context(std::array<std::uint32_t, 3>, diagnostics::Failure &);
        bool pop_field_context(diagnostics::Failure &);
        /** @brief 按 presence、原生数量宽度及逻辑对齐读取无子引用的载荷。
         * @note 数量为零仍执行非空 presence 所要求的对齐与槽写回；不把 presence 当成 alias。
         */
        bool read_counted_payload(std::uint64_t header,
            std::size_t pointer_offset,
            std::size_t count_offset,
            std::size_t count_width,
            std::size_t element_size,
            std::size_t alignment_mask,
            diagnostics::Failure &,
            bool signed_count = false,
            std::uint32_t extra = 0);
        /// @brief 将稳定头及原始来源视图交给内容消费者；reader 保持来源所有权。
        bool release(const Directory &,
            std::shared_ptr<Reader>,
            Memory &operation_output,
            diagnostics::Failure &operation_failure);
        bool memory(std::uint64_t at,
            std::size_t size,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool value(std::uint64_t at,
            std::size_t size,
            std::uint64_t &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool close_scope(const DirectoryEntry &, std::uint64_t entry, diagnostics::Failure &operation_failure) const;
        bool close_size(diagnostics::Failure &operation_failure) const;
        bool key(std::size_t ordinal,
            const Directory &,
            std::optional<std::uint64_t> &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool direct_name(std::size_t ordinal,
            const Directory &,
            std::optional<std::string> &operation_output,
            diagnostics::Failure &operation_failure) const;
        const std::set<std::string> &strings() const {
            return string_table;
        }
        bool origin(std::size_t ordinal,
            const Directory &,
            std::optional<std::size_t> &operation_output,
            diagnostics::Failure &operation_failure) const;
        std::size_t physical() const {
            return physical_blocks;
        }
        /// @brief 当前目录遍历的逻辑页、来源映射、注册头及字符串工作集估计，单位为字节。
        std::uint64_t retained_bytes() const;

        bool write(std::uint64_t, std::uint64_t, std::size_t, diagnostics::Failure &);
        bool reserve(std::size_t, diagnostics::Failure &);
        bool take(std::uint64_t, std::size_t, diagnostics::Failure &);
        /// @brief 读取顺序载荷；非零stream11仅分配零初始化空间并返回payload_available=false。
        bool load(std::uint64_t, std::size_t, bool &payload_available, diagnostics::Failure &);
        bool alias(std::uint64_t, bool indirect, diagnostics::Failure &);
        bool own(ByteSpan, std::uint64_t &, diagnostics::Failure &);
        void collect_string(ByteSpan);
        /// @brief 在资产帧内读取模型固定根头及其字段。
        bool read_model_record(std::uint32_t kind, std::uint64_t header, diagnostics::Failure &);
        bool read_model_body(std::uint64_t header, diagnostics::Failure &);
        bool read_surface_set(std::uint64_t header, diagnostics::Failure &);
        /// @brief 按表面声明消费有序的几何、刚性、细分和混合形状子体。
        bool read_surface_fields(std::uint64_t surface, diagnostics::Failure &);
        bool read_skeletal_fields(std::uint64_t header, diagnostics::Failure &);
        bool read_shared_buffer(std::uint64_t header, diagnostics::Failure &);
        bool push_stream(std::size_t, diagnostics::Failure &);
        bool pop_stream(diagnostics::Failure &);
        bool align(std::size_t mask, diagnostics::Failure &);
        bool cursor(std::uint64_t &, diagnostics::Failure &) const;
        bool read_array(std::uint64_t slot,
            std::size_t count,
            std::size_t stride,
            std::size_t mask,
            bool presence,
            std::optional<std::uint64_t> &,
            diagnostics::Failure &);
        /** @brief 读取新内联数组，在同一共享区内处理其子字段；alias 只修复来源槽。 */
        bool read_fields(std::uint64_t slot,
            std::size_t count,
            std::size_t stride,
            std::size_t mask,
            bool presence,
            const std::function<bool(std::uint64_t, diagnostics::Failure &)> &,
            diagnostics::Failure &);
        /// @brief 原生捕获时记录已证ScriptString字段；值读取不改变逻辑页和游标。
        bool read_script_string_index(std::uint64_t, diagnostics::Failure &);
        bool read_string(std::uint64_t slot, diagnostics::Failure &);
        /// @brief 解析 NULL、alias、共享/私有内联和插入槽，并登记稳定头。
        bool read_asset(std::uint64_t slot, std::uint32_t kind, diagnostics::Failure &);

        /// @brief 仅在目标模型本体中记录实读字段，嵌入资产保留各自原生身份。
        void observe_model_field(std::uint64_t slot, iw_fastfile::ModelFieldRead field);
        bool capture_model = false;
        /// @brief 保存目标发生项的实读范围，外层封套和其他资产不进入本记录。
        void observe_field(std::uint64_t slot, iw_fastfile::ObservedField field) const;
        /// @brief 为实读记录借用有界布局，声明随来源快照保持到原始页关闭。
        void observe_layout(std::uint64_t header, const iw_fastfile::RecordLayout &layout);
        /// @brief 为已记录的成员标记提供方确认的原名、数量公式与分支。
        void describe_field(std::uint64_t slot,
            std::string_view name,
            std::string_view count_expression = {},
            std::string_view branch = {}) const;
        bool capture_fields = false;

    private:
        std::optional<std::uint64_t> model_header, model_owned_header;
        std::map<std::uint64_t, iw_fastfile::ModelFieldRead> model_fields;
        std::optional<std::uint64_t> observed_header, observed_owned_header;
        std::size_t observed_header_size = 0;
        mutable std::map<std::uint64_t, iw_fastfile::ObservedField> observed_fields;
        std::map<std::pair<std::uint64_t, std::size_t>, const iw_fastfile::RecordLayout *> observed_layouts;
        /** @brief 按 FF24 编码定位来源；bit36 使用最外层资产基址，低32位运算保留回绕。
         * @note 对应 03ad9570 / 0314bf60 的文件逻辑来源规则，不模拟运行时压缩整理历史。
         */
        bool reference_target(std::uint64_t packed, bool indirect, std::uint64_t &, diagnostics::Failure &) const;
        /// @brief 保留已读原生头及其来源，不解释传入地址之外的临时调用槽。
        bool retain_asset(std::uint32_t kind, std::uint64_t header, std::uint64_t &, diagnostics::Failure &);
        friend bool read_native(
            Reader &, const Directory &, std::size_t, NativeSerialization &, diagnostics::Failure &, std::stop_token);
        bool registered(std::size_t, const Directory &, std::uint64_t &, diagnostics::Failure &) const;
        std::optional<Capture> native;
        /// @brief 借用已经完成 FF / FP 打开和补丁装配的来源读取者；release 后由 Memory 保持所有权。
        Reader &reader;
        std::stop_token cancel;
        std::array<iw_fastfile::LogicalMemory, 16> streams;
        std::array<std::size_t, 16> positions{};
        std::size_t stream = 15, shared = 0, physical_blocks = 0;
        std::vector<std::size_t> stream_stack, stream_starts;
        /// @brief 原生字段上下文，不是执行器寄存器或宿主地址；16 表示不切换流。
        std::vector<std::array<std::uint32_t, 3>> field_contexts{{0, 16, 0}};
        std::vector<std::pair<std::uint32_t, std::array<std::size_t, 16>>> assets;
        /// @brief 稳定头和必须跨流1复用保留的原始字节；没有宿主或游戏对象指针。
        Bytes heap;
        /// @brief 目录遍历保留来源映射及已读头字段，避免为稳定头读取全部字段。
        iw_fastfile::LogicalMemory index_headers;
        std::unordered_map<std::uint64_t, std::size_t> header_origins;
        std::unordered_map<std::uint64_t, std::uint32_t> kinds;
        bool retain_payload = true;
        std::set<std::string> string_table;
    };
}
