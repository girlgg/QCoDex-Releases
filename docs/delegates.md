# 委托与事件

链接 `QCoDex::Delegates`，包含 `<qcodex/delegates/delegate.hpp>` 或 `<qcodex/delegates/event.hpp>`；库只依赖 C++23 标准库。

```cpp
using namespace qcodex::delegates;
Delegate<int(int)> transform;
transform.BindLambda([](int value) { return value * 2; });
auto result = transform.Execute(3);
transform.Unbind();

Event<void(int)> changed;                 // 由实际业务对象持有
const auto subscriptions = changed.Subscriptions(); // 对外只暴露此视图
Connection connection = subscriptions.Subscribe([](int value) { /* 使用 value */ });
changed.Broadcast(7);                    // 只有拥有者能广播
connection.Disconnect();                // 析构也会断开
```

`Delegate<R(Args...)>` 支持函数 / 可复制 lambda 构造和 `BindLambda`，`Bind(object_ptr, member)` 为非拥有成员绑定，`BindWeak(weak_ptr/shared_ptr, member)` 为弱成员绑定。支持 const 成员；弱绑定不延长对象的常驻寿命，但会在调用期间锁定共享对象。普通捕获与裸指针寿命仍由调用方保证。

`IsBound()` 是当时的查询，不能保证弱目标在下一次调用时仍有效。`Execute` 在空绑定或弱目标失效时调用 `std::terminate()`，交由程序的缺陷处理；非 void 不生成默认返回值。void 的 `ExecuteIfBound` 安全跳过空绑定 / 失效弱对象，并返回是否实际调用。单播不是一次性调用，业务的一次结算协议由调用方拥有。

委托可复制：副本共享可调用对象及其捕获状态，但各自重新绑定 / 解绑互不影响。移动后源为空。执行持有当前绑定，允许回调中重新绑定 / 解绑自身。绑定不序列化。对同一委托对象的修改与其他访问必须由调用方同步；并发执行及共享捕获的线程安全由回调保证。异常原样传播，不吞掉回调缺陷。

`Event<void(Args...)>` 不可复制、不可移动；事件挂在实际拥有者上，不建立全局总线。`SubscriptionView` 可复制，只允许订阅；事件销毁后视图失效，订阅返回空连接。`Connection` 不可复制、可移动；移动赋值先断开旧连接，源不再持有连接。`IsConnected` 查询注册状态，弱目标失效不自动删除注册。销毁事件会断开全部连接；连接晚于事件销毁也安全。

订阅注册、移除、快照与 `DisconnectAll` 在库内同步。广播按注册顺序获取快照，释放管理锁后在当前线程依次调用；不调度任务、不切换线程、不等待异步工作。广播期间新增订阅在后续广播（含递归广播）中可见；移除订阅后，快照中尚未开始的调用会跳过。断开不等待已经通过存活检查的并发调用，故不能作为普通 lambda 捕获对象的销毁屏障。允许回调中退订自身、移除其他订阅、添加订阅或递归广播。并发广播可能同时调用同一回调；回调负责自身状态同步。Connection 同一实例的并发访问、拥有者析构与其成员方法并发调用仍须外部同步。回调异常会终止本轮广播并向上传播。值参数向每个订阅者复制，禁止 move-only 值和右值引用参数；引用参数借用广播调用期间的数据。

Jobs 的 Executor 完成回调使用单播，Task 终态观察和 `OnActivityChanged()` 调度事实订阅使用各自的事件；后者不复制业务进度，排队 / 配额变化先在队列锁内记录事实，再在锁外通知。Jobs 保留终态发布锁、晚到观察的立即排队、排队回调的取消门控和结果消费协议；观察者在终态广播后释放，普通 continuation 仍由 Jobs 自己管理。委托库不承担任务结算、GUI 投递或 Catalog 的关闭等待协议。
