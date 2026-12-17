#pragma once
#include <qcodex/lui/session.hpp>
#include <set>
#include <unordered_map>

extern "C" {
#include <lua.h>
#include <lauxlib.h>
}

namespace qcodex::lui {
    /// @brief 被隔离的场景请求引用。仅供挂接时识别并跳过，不能解释为控件槽位。
    inline constexpr char scene_reference_type[] = "qcodex.lui.sceneReference";
    /// @brief 会话内控件。槽位不复用，Lua 对象由注册表保持至文档释放。
    struct Element {
        WidgetNode node;
        int ref = LUA_NOREF;
        std::vector<int> callbacks;
        int parent = -1;
        int priority = 0;
        bool closed = false, disabled = false;
        std::string text;
    };

    /** @brief 单个 VM 的执行上下文。通过分配器用户指针定位，寿命覆盖 lua_close。 */
    struct Execution {
        std::size_t memory = 0;
        int root = LUA_NOREF;
        int instructions = 10'000'000;
        bool started = false;
        PreviewInputs environment;
        bool initializing = false;
        bool bootstrapping = false;
        std::function<bool(std::string_view)> matches_entry;
        std::uint64_t (*image_key)(std::string_view) = nullptr;
        /// @brief 启动清单实际声明的模块。类型键只索引声明，最终以 Lua 注册结果为准。
        std::unordered_map<std::uint64_t, std::string> declared;
        /// @brief 当前启动清单的控件命名空间及本次 VM 剩余的类型查找预算。
        std::set<std::string> widget_scopes;
        unsigned probes_left = 512;
        std::set<std::string> type_modules;
        std::size_t deferred = 0;
        std::stop_token stop;
        Session *session = nullptr;
        const ModuleReader *reader = nullptr;
        diagnostics::Failure failure;
        ExecutionReport report;
        std::vector<Element> elements;
        /// @brief 同一个本地化键可在不同列表行中带不同的替换参数。
        struct LocalizedCall {
            std::uint64_t key;
            std::vector<std::string> arguments;
        };
        std::unordered_map<std::string, LocalizedCall> localized;
        WidgetTree tree;
        Parameters parameters;
        /// @brief 登记本次实际访问的参数，返回冻结输入中的覆盖值，缺省返回空指针。
        const ParameterValue *parameter(std::string key, Parameter original);
        /// @brief 仅供模型读取和只读查询使用。存在覆盖时将一个值压栈。
        bool push_input(
            lua_State *, std::string key, std::optional<ParameterValue> fallback = {}, bool list_size = false);
        /// @brief 订阅表由 Lua 模型持有。按嵌套回调记录最近一次实际写入的控件槽位及属性。
        std::vector<const void *> active_subscriptions;
        std::unordered_map<const void *, std::set<std::pair<std::size_t, std::string>>> subscription_writes;
        std::size_t animation_segments = 0;
        std::size_t writes = 0, trace_bytes = 0;
        bool constructing = false;
        std::unordered_map<const void *, std::size_t> sources;
        /// @brief 与 report.entries 一一对应的注册表强引用。普通导出没有工厂键。
        struct FunctionRef {
            int closure = LUA_NOREF;
            int key = LUA_NOREF;
        };
        std::vector<FunctionRef> functions;
        std::vector<std::size_t> active;
        std::unordered_map<std::string, std::size_t> resolved;

        static void *allocate(void *, void *, std::size_t, std::size_t);
        static Execution &from(lua_State *);
        bool run(lua_State *,
            Session &,
            std::string_view,
            const ModuleReader &,
            PreviewInputs,
            diagnostics::Failure &,
            std::stop_token);
        ModuleCall &current();
        std::string stack(lua_State *) const;
        void retain(lua_State *, int, std::string, std::string);
    };

    /// @brief 安装 FF24 模块初始化所需的原生入口，不引入宿主文件系统或游戏服务。
    void bind_ff24(lua_State *);
    /// @brief 注册 FF24 控件构造所需的受限宿主接口。
    void bind_elements(lua_State *);
    /// @brief 在原生数据源类加载后登记已核验的框架字段，不向模型写入业务值。
    void bind_sources(lua_State *);
    /// @brief 为栈顶原版大厅工具模块设置独立环境，只允许预览所需界面函数发布。
    void prepare_lobby_module(lua_State *);
    /// @brief 执行原始启动脚本，在预览环境中按需加载清单声明。
    void startup(lua_State *);
    /// @brief 允许匿名入口按脚本实际访问的命名空间引用其自身。
    void link_anonymous_entry(lua_State *);
    /// @brief 当前 require 来自启动清单时，登记可延迟加载的请求。
    bool defer_module(lua_State *, std::string_view);
    /// @brief 在原版工厂表安装保留注册来源的包装函数。
    void observe_builder(lua_State *);
    /// @brief 从已初始化的入口中选择唯一工厂，调用后校验并发布可达的树。
    void construct_widget(lua_State *);
    /// @brief 登记元素类型、动态字段和显式支持的成员方法。
    void bind_classes(lua_State *);
    /// @brief 生成属性或调用参数的只读描述，不触发 Lua 元方法。
    std::string describe(lua_State *, int);
    /// @brief 记录宿主调用及其 Lua 栈，超限中止当前受保护调用。
    void note(lua_State *, const char *symbol, const char *action);
    /// @brief 计算 FF24 的全宽属性键，区别于目录名称键。
    std::uint64_t property(std::string_view);
    /// @brief 将字符串转为属性键或复制原有非字符串键。
    void push_key(lua_State *, int index);
}
