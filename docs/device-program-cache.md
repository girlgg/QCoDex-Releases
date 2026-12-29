# Shader 与设备缓存

| 缓存 | 内容与身份 |
| --- | --- |
| `materials::Compiler` | 同一规范化定义及静态 ProgramKey 的不可变 MaterialProgram 组合；单个实例取消不撤销共享组合 |
| `shader::CompilerCache` | CPU SPIR-V 与反射；键含编译器修订、HLSL 摘要、入口及 stage |
| `render::DeviceCache` | 同一实际 Vulkan Context 的 shader module、program / layout 和 pipeline |

CPU 编译缓存使用数据根 `cache/shaders/v2/`。内存映射的 `index.bin` 以带摘要的定长记录关联请求键、产物摘要及分卷范围。请求键包含工具链、源码哈希、入口和阶段，产物按 SPIR-V 与反射的 CBOR 内容去重。写者先追加并刷写 `artifacts_0000.bin` 等 1 GiB 分卷，再提交索引记录。已有读取者只吸收新增记录，忽略残缺尾部。单项内容校验失败时重编译。旧版不导入。材质检查、预编译和实际绘制共用线框、空深度入口的独立编译单元。设备模块和程序在同一 Context 按 SPIR-V 内容和阶段复用。

CMake 从固定 DXC、SPIRV-Tools / Headers 归档清单和 SPIRV-Reflect 来源清单生成工具链身份，核对 Reflect 提交一致性；实际 DXC 参数、stage profiles 和 SPIR-V 目标环境也进入身份。QCoDex 自有健壮访问、反射解释和 strip 语义使用单独的 transformation_compatibility，语义变化且未被依赖 / 参数变化覆盖时递增。该身份与磁盘 schema 分开；不包含程序版本、Git HEAD、时间或源码绝对路径。旧身份按普通未命中重新编译，无须迁移产物。runtime 将 CompilerCache 绑定现有 Jobs CPU 池；桌面和离线渲染按实际 pass 去重入口后调用 `start_compile_many`。完整 key 相同的在途编译共享，订阅者取消不取消其他订阅者，依赖未完成时不占后台 worker；失败和取消允许重试。普通同步 compile / compile_many 在调用线程执行，并与异步订阅共用同一个在途记录。异步所有者读盘未命中后通过 Jobs Promise 等待编译名额，等待时释放 worker，获得名额后由原 CPU 池恢复实际编译；名额覆盖后端编译及其恢复调度预留，不覆盖读盘、写盘或等待准入；active / peak_active 表示已获准入的名额数。默认最多 8 个，0 表示取消额外限制。前台优先，每连续三个前台准入后允许等待的后台推进；恢复仍携带原优先级。Scope 关闭取消并结清所有者，调度拒绝也结算在途记录，不留下永久失败。订阅者取消只撤销自身需求，最后一个需求取消时才停止共享编译；仍有其他需求时，同步所有者需要完成共享工作后才返回取消。取消收尾中的旧记录不再接受新需求，重试创建新尝试，旧所有者只能移除自己的记录。

CPU 完成结果使用 `libraries/cache` 的不可变对象、成本、LRU 和失效代次合同，默认保留预算 **128 MiB / 4096 项**，构造时可传入 `cache::Configuration`。成本包括 SPIR-V、字符串、反射向量及递归布局的容量估计，共享子布局按每个根完整计费；不含分配器开销、在途源码/编译器内存、磁盘、GPU 或外部文档/program 保留的引用。这是缓存引用预算，非进程内存上限。命中只做查询和更新时间，预算回收仅在保留新结果时触发；淘汰不破坏外部 shared_ptr。在途索引在成功、失败、取消或拒绝调度后移除，完成任务不另作第二套产物缓存。

一个批次的相同不可变源码只准备一次 SHA256，内部已准备请求同时供 key、调度、后端与 Artifact 使用；入口、stage、工具链及实际编译策略仍完整区分。公共请求接收源码文本或共享只读文本，不接受外部摘要；共享文本在请求及计划持有期间不得通过其他别名修改。产物完整性摘要与缓存文件 schema 独立保留。

反射适配优先读取固定 SPIRV-Reflect 的 descriptor、BlockVariable、TypeDescription 和 numeric 字段。仅补充公开字段缺失的多维数组逐层 ArrayStride、数组递归丢失的成员 MatrixStride、workgroup 逻辑存储以及 Index / Sample / Centroid 装饰；runtime array 的维数从 TypeDescription 读取；不从 padded_size 猜对齐。gl-layout、矩阵物理次序、成员 offset 和 runtime array 至少一个元素的最小绑定保持现有主机 ABI。push constants 及 component packed / array / matrix 阶段 IO 无法由当前公共 program ABI 完整表达，继续明确 unsupported；Ray Query 的 acceleration_structure 资源保留。设备能力由 Render 核验，SamplerState 过滤策略由材质合同声明。顺序仍为 SPIRV-Tools 验证、反射、移除反射信息、再次验证。来源依据为固定库 `spirv_reflect.h/.c` 及 [DXC SPIR-V 映射手册](https://github.com/microsoft/DirectXShaderCompiler/blob/main/docs/SPIR-V.rst)。

DeviceCache 还在首次实际降噪准备时串行探测并缓存本 Context 的 OIDN / OptiX 能力，设置页不读取或触发该探测；缓存不持久化，实际 Context 替换后重新建立。能力命中不替代每个执行器的 GPU UUID、外部内存 / 信号量及资源准备检查。

DeviceCache 由 app 显式创建并注入，共享不可变对象；描述符、图像状态、可变缓冲及上传留在文档 / 帧执行器。对象保持 Context，提交者负责 fence 退休，不跨设备借用。

同一 Context 还以弱索引共享已完成上传 / 建立的只读几何、图像、采样器和静态 BLAS 分配。上传批次先转换到共同读取状态，提交所有者确认真实 fence 后才公开；新视图创建自己的访问状态和 descriptor，不共享文档可变状态。缓存本身不保活这些分配，所有视图退休后即可释放。不可变来源对象的完整身份键按其强弱所有权核对后复用，避免同一已核验来源在每个视图再次哈希全部顶点；来源对象改变仍重新核验。

GPU 同 key 合并创建，取消不保存为永久失败；外部仍持有的对象不回收。设备 shader / program 以 128 个 inactive、graphics / compute 以 512 个为批量回收目标；命中只更新时间，新增键累计达到相应批次再扫描空闲项，批次之间可以暂时超过目标。

每个 Context 同时持有真实 `VkPipelineCache`。图形和 compute 创建通过该缓存并串行保护它；桌面主窗口、独立预览捕获与离线渲染将兼容内容原子保存为 shader 缓存目录下的 `driver-pipelines.bin`。加载检查驱动版本、Vulkan 缓存 header、vendor/device 和 pipelineCacheUUID；不兼容、损坏或驱动拒绝的内容回到空缓存。缓存读取 / 保存工作缓冲登记 CPU 成本，驱动快照按可用提交量与物理内存的八分之一限制，最多 512 MiB，额外计入驱动版本字段，保存由桌面事件循环结束、独立捕获及离线任务收尾显式调用，Context 析构不写文件；pipeline 创建及取快照由私有 DriverCache 串行保护，文件发布在锁外执行。保存失败不改变渲染结果。该驱动缓存与 DeviceCache 的对象复用分别计时，不报告无法观察的驱动命中率。

同一桌面会话的主窗和原生浮窗共享实际 Context、队列与 DeviceCache。窗口各自拥有呈现和帧同步，输出纹理按实际窗口的提交状态退休。

报告的 `device_programs.before/after` 为设备缓存累计快照，renderer 内直接复用不额外计 lookup；program 时间包含 shader 工作。CPU / GPU 缓存计数不代表驱动内部命中。采样入口见[性能](performance.md)。

静态 BLAS 的 scratch 在其 build fence 退休后释放，结构和输入仍按使用寿命保留。静态几何与 BLAS 可按实际资源身份从先前视图或帧槽复用，结构持有其输入分配直到退休；可变 TLAS、descriptor 和累积历史留在相应视图。名称及相机不进入网格身份，尺寸改变只替换相关目标。技术与离线输出见[统一渲染](rendering.md)。
