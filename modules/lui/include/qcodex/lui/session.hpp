#pragma once
#include <variant>
#include <qcodex/asset/source.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <array>
#include <functional>
#include <memory>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>
#include <stop_token>

namespace qcodex::lui {
    /** @brief 已按来源和长度核验的原生字节码。模块路径只来自本次请求，直接打开时留空。 */
    struct Script {
        asset::AssetRef asset;
        std::shared_ptr<const asset::ISourceLease> lease;
        std::string module_path;
        std::uint32_t stored_bytes = 0;
        bool compressed = false;
        std::vector<std::uint8_t> bytecode;
        /// @brief 由原生读取器核对匿名模块在运行时访问的自身全名，不进行目录查询或补名。
        std::function<bool(std::string_view)> matches_module;
        /// @brief 由来源读取器提供字符串到原生 Image 键的转换。
        std::uint64_t (*image_key)(std::string_view) = nullptr;
    };

    /** @brief 实际加载的函数及其字节码统计。常量和指令按全部原型累计。 */
    struct Module {
        asset::AssetRef asset;
        std::shared_ptr<const asset::ISourceLease> lease;
        std::string module_path, sha256;
        std::size_t stored_bytes = 0, bytecode_bytes = 0;
        bool compressed = false;
        unsigned version = 0, flags = 0;
        std::size_t prototypes = 0, instructions = 0, upvalues = 0, strings = 0, hashes = 0;
    };

    /// @brief 入口或一次实际 require。调用方为空表示入口，缓存命中不重复加载。
    struct ModuleCall {
        std::string caller, request, asset_id, path;
        bool cached = false, completed = false, initialization = false;
        /// @brief 按类型查找的模块不视为脚本提供的名称证据。
        bool type_lookup = false;
    };

    /// @brief 运行时获得的 Lua 函数。区分框架注册与普通模块导出。
    struct Entry {
        std::string asset_id;
        /// @brief 保留注册时的原始字符串或类型和全宽 Hash。普通函数导出标记为 return。
        std::string name, kind;
        /// @brief 所属 Lua 环境中引用该闭包的唯一字段，未找到或存在别名时留空。
        std::string field;
    };

    /// @brief 原生调用的处理决定，保留参数数量和发生位置。
    struct NativeCall {
        std::string asset_id, symbol, action, stack;
        int arguments = 0;
    };

    /// @brief 仅包含诊断和函数元数据，实际闭包归会话持有。
    struct ExecutionReport {
        std::vector<ModuleCall> modules;
        std::vector<Entry> entries;
        std::vector<NativeCall> calls;
        std::string traceback;
    };

    /// @brief 控件在原始 Lua 中的构造、层级操作、属性写入或注册记录，数值按调用顺序保留。
    struct WidgetCall {
        std::string group, method, value, source;
    };

    /// @brief 构造时最后生效的二维状态。动画目标与来源只进入 history。
    struct LayoutInputs {
        /// @brief 左右上下锚点，随后是相同顺序的逻辑单位偏移。未写入分量沿用原版零初值。
        std::array<double, 8> bounds{};
        std::array<bool, 8> written{};
        /// @brief 两轴的增量缩放，0 表示原尺寸。
        std::array<float, 2> scale{};
        float rotation_degrees = 0;
        double alpha = 1;
        /// @brief FF24 属性 65，预览使用局部亮度增益，范围为 [-1,1]。
        float brightness = 0;
        std::array<float, 3> rgb{1, 1, 1};
        /// @brief 静态标签行的间隔（逻辑单位）及居中请求。未建行的容器保持自由定位。
        std::optional<float> tab_spacing;
        bool center_tabs = false;
        /// @brief 堆叠容器轴向参数。间距也计入本元素在父堆叠容器中的尺寸。
        float spacing = 0;
        float stack_padding = 0;
        /// @brief 堆叠父容器按主轴写入的设计单位边距。
        float leading_margin = 0, trailing_margin = 0;
        float stack_alignment = 0;
        bool ignore_invisible = false;
        unsigned pivot_flags = 5;
        bool visible = true, children_first = false;
    };

    /// @brief 设计空间逻辑坐标。
    struct Point {
        float x = 0, y = 0;
    };

    /// @brief 保留原始边方向，允许负宽高。
    struct Rect {
        float left = 0, right = 0, top = 0, bottom = 0;
    };

    /// @brief 父子锚点解析结果与累积二维变换后的四角，按左上、右上、右下、左下排列。
    struct ComputedLayout {
        Rect rect;
        std::array<Point, 4> corners{};
        float alpha = 1;
        /// @brief 按父子层级相乘的 RGB，独立于色彩特效。
        std::array<float, 3> rgb{1, 1, 1};
        bool visible = true;
    };

    /// @brief 当前图片的原生键与采样范围。UV 可反向，不钳制到单位区间。
    struct ImageState {
        std::optional<std::uint64_t> key;
        /// @brief 被 SetMask 指定的输入节点不作为普通图片叠加。
        bool mask = false;
        /// @brief 树中遮罩节点索引。构造期使用 VM 索引，发布前转换。
        std::optional<std::size_t> mask_node;
        bool stencil = false;
        /// @brief SetupMaskCornerSize 原始设计单位，视觉预览按圆角半径近似。
        float mask_radius = 0;
        /// @brief PixelGrid 原始尺寸按块宽、块高、间隙宽、间隙高排列。提交时按根画布比例量化。
        bool grid_enabled = false;
        std::array<int, 4> grid_size{};
        float grid_contrast = 0;
        /// @brief 分片边距与对应 UV 比例，依次为左、右、上、下。
        std::array<float, 4> margins{}, fractions{};
        bool auto_slice = false;
        /// @brief 原生纯色矩形，显式清空图像及动态占位不绘制。
        bool solid = false;
        /// @brief 已识别的 Lua 混合方式，空值沿用普通透明度。
        std::string blend;
        /// @brief TweenProperty 62 的求值结果。独立于底图透明度，未声明时为空。
        std::optional<float> scrolling_overlay_alpha;
        float u_min = 0, u_max = 1, v_min = 0, v_max = 1;
    };

    /// @brief 文本即时状态，原文和键分离，字号以设计单位表示。
    struct TextState {
        std::string value;
        /// @brief 原版 Localize 的位置参数，缺失值不替换为计数。
        std::vector<std::string> arguments;
        std::optional<std::uint64_t> key, font;
        float size = 0, minimum = 0;
        std::string horizontal, vertical;
        bool uppercase = false, wrap = false;
        /// @brief SetParentHasFocus 写入的父控件焦点状态。
        bool parent_focused = false;
    };

    /// @brief 当前构造使用的语言记录、原生字体及其来源租约。字节由文档持有。
    struct TextResources {
        std::map<std::uint64_t, asset::DisplayNames> translations;
        std::map<std::uint64_t, std::vector<std::uint8_t>> fonts;
        std::vector<std::shared_ptr<const asset::ISourceLease>> leases;
    };

    /// @brief 树中控件的最终状态和脚本调用历史，子节点索引按挂接后的兄弟顺序排列。
    struct WidgetNode {
        std::string name, type;
        std::vector<std::size_t> children;
        std::vector<WidgetCall> history;
        LayoutInputs inputs;
        ImageState image;
        TextState text;
        ComputedLayout layout;
        /// @brief 原脚本声明的模型路径。空路径不参与列表归属判断。
        std::string model_path;
        /// @brief 当前实例的有效订阅。只在脚本明确绑定时提供属性和来源。
        struct Binding {
            std::string property, source, path;
        };
        std::multimap<std::string, Binding> bindings;
        /// @brief 当前状态声明和已核实的序列键。仅保留文字与树内片段索引，不持有 Lua 对象。
        std::string active_state;
        std::vector<std::string> states;
        std::map<std::string, std::string> sequences;
        std::map<std::string, std::size_t> visual_clips;
        /// @brief TabManager 原始零基索引。隐藏页不参与重编号，内容引用只读。
        std::optional<int> tab_index, active_tab;
        bool disabled = false;
        std::string tab_reference;
        /// @brief 仅关联原始注册的外观轨道，不保存或触发事件处理器。
        std::optional<std::size_t> hover_clip, release_clip, press_clip;
    };

    /// @brief 单次原版调用中的属性片段。时间为相对调用起点的毫秒，颜色按 RGB 分量保存。
    struct AnimationSegment {
        std::size_t target = 0;
        /// @brief 同步显示兄弟实例时仍保留实际发起调用的控件及调用栈。
        std::size_t owner = 0;
        std::string source;
        std::string property, raw;
        double start = 0, duration = 0;
        int easing = -1;
        bool callback = false, discrete = false, continuation = false;
        /// @brief 重复区间起点、周期（毫秒）和总次数。负次数无限重复。
        double origin = 0, period = 0;
        int repetitions = 1;
        std::array<double, 3> from{}, to{};
        unsigned channels = 0;
    };

    /// @brief 已执行序列、未触发注册或一次直接写入。发布后仅引用当前树中的存活节点。
    struct AnimationClip {
        std::size_t owner = 0;
        std::string name, source;
        double trigger = 0, duration = 0;
        bool dormant = false, direct = false, automatic = false, tab_focus = false;
        std::vector<AnimationSegment> segments;
    };

    /// @brief 工厂成功返回并完成层级检查后交付的只读树，索引只在本快照有效。
    struct WidgetTree {
        std::string factory;
        std::vector<AnimationClip> animations;
        std::vector<WidgetNode> nodes;
        /// @brief 线框绘制顺序，保留隐藏控件供层级面板检查。
        std::vector<std::size_t> draw_order;
        /// @brief 变换后所有控件的并集，用于适应画布。
        Rect extent;
        /// @brief 独立入口依赖未知父级尺寸时，按参考设计空间计算。
        bool reference_parent = false;
    };

    /// @brief 标签外观不可预览的原因。没有可用轨道时不修改调用方片段。
    enum class TabAppearance {
        ready,
        unavailable,
        incompatible,
        missing_sequence,
        missing_tracks
    };
    /// @brief 用同一管理器下匹配的标签子树生成选中与取消选中轨道，不修改页面或文字。
    TabAppearance tab_appearance(const WidgetTree &tree, std::size_t manager, std::size_t target, AnimationClip &clip);
    /// @brief 预览支持的混合模式与动画轨道编码。未知模式返回空。
    std::optional<unsigned> blend_index(std::string_view name);
    /// @brief 从当前可见值开始过渡，保留同一轨道的后续关键帧。
    void start_transition(const WidgetTree &current, AnimationClip &clip);
    /// @brief 将鼠标外观叠加在当前帧之上，保留无关循环属性。
    void overlay_visual(WidgetTree &frame, const AnimationClip &clip, double time);
    /// @brief 从静态编辑副本按绝对毫秒采样，不运行 Lua。输出树须与输入同拓扑。
    bool sample_animation(const WidgetTree &base, const AnimationClip &clip, double time, WidgetTree &output);
    /// @brief 将已启动的独立动效叠加到同拓扑画布，手动采样属性优先。时间单位为毫秒。
    bool sample_effects(const WidgetTree &base, double time, const AnimationClip *selected, WidgetTree &output);
    /// @brief 返回分量数，零表示只记录来源、无法连续采样。
    unsigned animation_value(const WidgetNode &, std::string_view property, std::array<double, 3> &value);

    /// @brief 控件原生属性组。沿已核对的 Lua 父类链从派生类到基类枚举。
    enum class PropertyGroup {
        text,
        font,
        image,
        slice,
        appearance,
        transform,
        layout
    };
    std::vector<PropertyGroup> property_groups(const WidgetNode &);

    /// @brief 对已验证拓扑的预览副本重新计算布局，失败时须丢弃本次求值。
    bool compute_layout(WidgetTree &);

    /// @brief 单个文档可提供的标量。未覆盖与空字符串、零和 false 分开表示。
    using ParameterValue = std::variant<std::string, double, bool>;
    using Overrides = std::map<std::string, ParameterValue>;

    /// @brief 本次实际访问的参数。控件索引仅在当前实例树内有效。
    struct Parameter {
        std::optional<ParameterValue> original;
        std::optional<std::size_t> node;
        /// @brief 原版 DataSourceFromList 实际读取过该模型作为列表长度。
        bool list_size = false;
    };
    using Parameters = std::map<std::string, Parameter>;

    /// @brief 选择入口工厂并冻结本次预览参数。
    struct Construction {
        std::string factory;
        int controller = 0;
        /// @brief 入口工厂的布尔参数，原生属性键的 16 位十六进制表示，空格分隔 key=true 或 key=false。
        std::string flags;
        /// @brief 本次构造前桌面确有鼠标输入。无输入证据时不初始化 input.type。
        bool mouse_input = false;
        Overrides overrides;
    };

    /// @brief 调用方指定的框架初始化顺序与预览查询值，初始化模块名不作为名称候选。
    struct PreviewInputs {
        std::span<const std::string> initialization;
        std::optional<bool> frontend;
        std::optional<Construction> construct;
        /// @brief 构造期间仅查询当前目录内的唯一模块，查无结果与查询失败分开返回。
        std::function<bool(std::string_view, bool &, diagnostics::Failure &)> find_module;
    };

    /// @brief 同步读取脚本请求的模块。只在执行期间借用调用方的目录视图。
    using ModuleReader = std::function<bool(std::string_view, Script &, diagnostics::Failure &)>;

    /** @brief 持有独立 Lua 状态、函数和来源租约，只由所属执行上下文访问。 */
    class Session final {
    public:
        Session();
        ~Session();
        Session(const Session &) = delete;
        Session &operator=(const Session &) = delete;
        /** @brief 二进制加载，成功时保留函数和来源租约，不调用模块正文。 */
        bool load(const Script &, diagnostics::Failure &, std::stop_token = {});
        /** @brief 对唯一入口执行模块初始化，按需在同一受限上下文中构造控件。失败后仅可读取诊断并销毁会话。
         * @param[in] module 入口的原始模块名，按资产 ID 打开时为空。
         * @param[in] inputs 按顺序执行框架模块，前端状态缺省时不推断查询结果。
         */
        bool execute(std::string_view module,
            const ModuleReader &,
            PreviewInputs inputs,
            diagnostics::Failure &,
            std::stop_token = {});
        /// @brief 借用执行报告，随会话销毁失效。
        const ExecutionReport &report() const;
        /// @brief 借用构造完成的实例树。未请求构造或执行失败时为空。
        const WidgetTree &tree() const;
        /// @brief 借用当前构造发现的输入与原始值，生命周期与会话相同。
        const Parameters &parameters() const;
        /** @brief 按加载顺序借用模块信息，下一次加载或销毁会话后失效。 */
        std::span<const Module> modules() const;

    private:
        struct State;
        std::unique_ptr<State> state;
    };
}
