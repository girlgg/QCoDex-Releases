# 统一渲染的职责与执行约定

实现与产品入口见[统一渲染与离线输出](rendering.md)。本页维护架构约定，运行证据留在本地 `.local/tasks/`，不记录阶段日志。

[多渲染管线设计提案](render-pipeline-design.md) 讨论后续扩展与接入边界。

## 职责

| 部分 | 实际职责 |
| --- | --- |
| Preview | 来源 / lease / 代次核验、文档和动画求值、几何及图像输入冻结 |
| Materials | 程序、参数和绑定、表面能力声明、局部 preparation / accumulation / contribution / resolve 与实际 blend / depth / stencil / coverage |
| [QCoDexPipeline](render-pipeline-phase-one.md) | 来源投影、全局帧资源与技术顺序、准备视图和逐帧算法 |
| Render | RenderScene、RenderView、FrameSnapshot、pass 依赖检查、设备资源、GPU 执行和输出 |
| Vulkan | 设备、对象、命令、队列外部同步、真实 fence、分配预算和驱动 pipeline cache |
| Jobs | 真正异步的 CPU 准备、共享 shader 编译及完成依赖；不替代 GPU barrier |
| ApplicationOperations / Export | 离线请求与容量一背压、完整 RenderedFrame、PNG 工厂和原子发布 |

几何入口共用于模型、地图、动画、组装及材质球 / 平面。Render 只消费自有数据和明确借用的 BufferSource，不解释游戏格式。合法 MaterialContracts 与 material-library BRDF 依赖继续保留，没有通用 RHI、插件 ABI、固定生命周期注册器或另一套材质谓词。

## 场景、视图和帧图

RenderScene 共享不可变几何与放置拓扑；RenderView 持有相机相关数据、尺寸、独立帧槽与设备历史。PreparedView 持有本次视图的累计身份、环境更新和水面刷新状态。Renderer::OpenRequest 汇集一次候选的场景 / 计划 / 复用配置；FrameSnapshot 是同步录制输入，其 span、pose、rotation 借用仅持续到 record 返回。离线任务的拥有型来源由 Preview 冻结，后续 GUI 操作不改变它。

相机、灯光和普通数值更新帧数据与历史；姿态更新关节 / 变形和所需 BLAS refit；图像 / 采样器更新绑定；静态变体才改变编译身份；尺寸更换相应帧资源。几何来源改变才重建几何及对应 AS。名称、选择及布局不进入几何或程序身份。

PassPlan 准备时解析资源身份，生成有种类的图像 / 缓冲 / AS 句柄，合并读写并建立 producer 依赖。颜色 / 深度附件、顶点 / 索引、清除、复制和 indirect 参数都有访问声明；缺少输入 / producer、格式 / usage 不符或破坏依赖的顺序返回普通诊断。透明排序继续在允许的 surface 范围中进行。

固定视锥可在准备时裁剪，录制按实际活动范围在图形队列顺序执行，没有捕获副作用裁剪，也没有提前加入多队列或并行录制框架。图像声明覆盖完整 view 的 mip / layer，上传明确指定子资源范围。帧内容、瞬态内容、跨帧历史及外部消费输出分别声明；分配仍由帧槽保留复用，不做别名复用。状态转换由原生执行集中处理，完整输出交给桌面合成前为 shader-read-only。

## CPU 准备与 GPU 完成

实际 pass 入口按完整编译 key 去重；CompilerCache 在 runtime 一次绑定现有 Jobs CPU 池，完成缓存与在途任务跨视图共享。后台场景 Work 在 shader 依赖未完成时释放 worker，再核验反射并准备 GPU program / pipeline / 独立资源。订阅者取消不终止其他订阅者的编译；失败和取消不保留永久 pending。同步编译函数保留为普通同步入口。

候选在帧边界核对来源、请求 ticket、尺寸和上传完成后安装。旧场景、纹理与 staging 保活到真实提交完成；CPU 完成、render thread 回调和 frameSwapped 都不能替代 GPU fence。离线提交后通过应用共享 SubmissionObserver 等待 fence 并恢复 Jobs 依赖，不为每个请求创建阻塞线程。

SDL3 桌面窗口共享 Vulkan Context，各自持有 surface、swapchain 和帧同步。队列接受命令后才推进视图历史，呈现失败不会撤销已提交的绘制。视图输出同时受渲染和最后一次窗口合成的 fence 约束。显式捕获时序不作为日常性能证据。

## 渲染技术和输出

前向保留透明与特殊材质多阶段语义；延迟仅处理声明兼容的表面，其他表面仍前向。G-buffer 保留表面合同，使用设备深度和有效位替代全精度世界位置。RayQuery AO 是光栅图中的可选 pass；路径追踪共享场景、材质输入、设备和输出，但有独立积分流程。

路径追踪采用 256×256 上限工作集：生成路径 → 压缩存活路径 → 间接追踪 → 按实际命中材质绑定组消费 → 下一次反弹 → 累积。材质组只处理自己的命中链表，空组工作数为零，不强制 bindless，也不为调度读回命中。状态工作集有界，历史仍随输出尺寸增长。

交互采用一个 sample 的批次，离线根据完成的 GPU timestamp 在 1–4 个 sample 内调整，最后批次裁切到指定数。该策略不是 GPU 抢占或固定帧时承诺。二次射线使用逻辑场景与 LOD，不沿用相机视锥剔除。相机、场景、姿态、材质、灯光和依赖变化使对应历史失效。

桌面直接合成 GPU 纹理，显式捕获才读回。离线在实际 GPU 完成与来源复核后产生 RenderedFrame，PNG 工厂验证颜色 / 布局并原子发布；序列一次只驻留一帧，取消保留已发布结果，迟到取消不伪装回滚。原始资产导出继续独立消费 native_fields。

## 资源和验证范围

DeviceCache 按实际 Context 共享不可变 shader / program / pipeline；驱动 VkPipelineCache 负责另一层复用和兼容持久化。自有 Vulkan 分配、上传 staging、CPU 读回 / 编码分别有预算，均不代表整个进程内存上限。没有为评估项强加 GLM / VMA 或下载新依赖；现有矩阵、深度、手性和 GPU ABI 保持。

必要验证分别检查完整 GUI / Console 构建、真实桌面 present 与切换 / 尺寸 / 清空 / 关闭、设备支持的技术、离线尺寸 / sample / 序列和发布边界。离屏吞吐不能证明桌面 present，构建不能证明外部 DCC 或全部原生材质外观。只记录实际执行和未覆盖分支，不新增测试 target 或历史矩阵。
