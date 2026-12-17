# Activision 渲染研究索引

[第四阶段计划](render-pipeline-phase-four.md)

2026-12-15 核对 [官方出版目录](https://research.activision.com/publications) 的 64 项。42 项渲染、数据与离线生产资料，另列 5 项邻近内容。使用目录发布日期，报告不同版本分别保留。链接取自各详情页，未逐个下载和核验附件。分组按计划首次重点参考的位置，不代表原版的执行顺序或采用情况。

## 五份分享如何用于 4.0

按问题查阅，年份只表示公开时间。PPTX 按幻灯片编号，PDF 按文件页序。2017 PDF 只取得部分内容，三份 PPTX 按可校验的幻灯片 XML 核对，未核验完整媒体和讲者备注。以下结论限已核对的页面和官方摘要。不同分享讨论的作品、硬件和实现阶段有差异。

| 分享 | 可用于核对的内容 | 对 4.0 的限制 |
|---|---|---|
| [Infinite Warfare 整帧](https://research.activision.com/publications/archives/rendering-of-call-of-dutyinfinite-warfare)，2017 | 官方摘要给出 Forward+、阴影、反射、GI 与体积效果的关系。PDF 第 6–7、12 页区分视锥外光源查询与常规模型 | 不把某种光源查询结构当作所有模型的主光照输入 |
| [软件 VRS](https://research.activision.com/publications/2020-09/software-based-variable-rate-shading-in-call-of-duty--modern-war)，2020 | 第 32–33、49–50、57、65、116 页分别核对预通道覆盖、着色率判定、模板、着色与解析，允许分项采用 | 四位覆盖输出只能解释一个阶段。认定整条 VRS 路径还要沿掩码追到实际降频和解析 |
| [引擎架构](https://research.activision.com/publications/2021/09/rendering-engine-architecture-at-activision)，2021 | 第 16、20–21 页把场景和视图准备、可见性、绘制列表、命令提交分开 | 用于确定职责边界。具体的线程分工和缓冲策略由实际调用与生命周期决定 |
| [几何架构](https://research.activision.com/publications/2021/09/geometry-rendering-pipeline-architecture)，2021 | 第 24–28 页讲剔除、压缩和索引展开。第 34–38 页给出 F+ 精细剔除。第 40–41 页的 V+ 以四边形列表和批次深度驱动图形着色 | 同一演讲同时展示单字预通道与三字光照绘制。对照时先配对阶段。逐像素重建也可能用计算入口，须另查提交方式 |
| [任务图](https://research.activision.com/publications/2023/06/Task-Graph-Renderer-at-Activision)，2023 | PDF 第 18–23 页区分定义、条件、建图句柄、执行回调和历史资源，第 36 页涉及内存复用 | 从任务登记到一帧内实际执行有多层条件。按读写关系、视图和资源版本判断依赖 |

## 4.0–4.1 帧图、资源调度和渲染架构

| 年份 | 研究入口 | 用途 | 原站附件 |
|---|---|---|---|
| 2023 | [Task Graph Renderer at Activision](https://research.activision.com/publications/2023/06/Task-Graph-Renderer-at-Activision) | 任务图与同步 | [PDF](https://research.activision.com/content/dam/atvi/activision/atvi-touchui/research/publications/body/reac2023_task_graph_renderer.pdf) · [视频](https://www.youtube.com/watch?v=pr8HaIaZfpk) |
| 2021 | [Rendering Engine Architecture at Activision](https://research.activision.com/publications/2021/09/rendering-engine-architecture-at-activision) | 引擎组织与并行 | [PPTX](https://www.activision.com/cdn/research/Rendering_Engine_Architecture_at_Activision_SIGGRAPH.pptx) |
| 2017 | [Rendering of Call of Duty: Infinite Warfare](https://research.activision.com/publications/archives/rendering-of-call-of-dutyinfinite-warfare) | Infinite Warfare 整帧路径 | [PDF](https://www.activision.com/cdn/research/2017_DD_Rendering_of_COD_IW.pdf) · [PPTX](https://www.activision.com/cdn/research/2017_DD_Rendering_of_COD_IW_V3.pptx) |

## 4.2–4.4 几何、覆盖和表面

| 年份 | 研究入口 | 用途 | 原站附件 |
|---|---|---|---|
| 2021 | [Geometry Rendering Pipeline Architecture](https://research.activision.com/publications/2021/09/geometry-rendering-pipeline-architecture) | 几何合并及混合着色 | [PPTX](https://www.activision.com/cdn/research/reac2021_geometry_pipeline_rendering_architecture_final.pptx) |
| 2020 | [Lima Oscar Delta! Scaling Content in Call of Duty: Modern Warfare](https://research.activision.com/publications/2020-09/lima-oscar-delta--scaling-content-in-call-of-duty--modern-warfar) | LOD 与内容规模 | [PPTX](https://www.activision.com/cdn/research/Raymond_Rulon_LimaOscarDelta_crop.pptx) |
| 2016 | [Efficient GPU Rendering of Subdivision Surfaces](https://research.activision.com/publications/archives/efficient-gpu-rendering-of-subdivision-surfaces) | GPU 细分 | [视频](https://www.youtube.com/watch?v=PTGTviYwolE) · [PDF](http://www.graphics.stanford.edu/~niessner/papers/2016/4subdiv/brainerd2016efficient.pdf) |
| 2017 | [Practical Multilayered Materials in Call of Duty: Infinite Warfare](https://research.activision.com/publications/archives/practical-multilayered-materials-in-call-of-dutyinfinite-warfare) | 多层材质组合 | [PPTX](https://www.activision.com/cdn/research/s2017_pbs_multilayered_slides_final.pptx) · [PDF](https://www.activision.com/cdn/research/s2017_pbs_multilayered_slides_final.pdf) |
| 2018 | [Material Advances in Call of Duty: WWII](https://research.activision.com/publications/archives/material-advances-in-call-of-dutywwii) | 表面算法演进 | [PDF](https://www.activision.com/cdn/research/MaterialAdvancesInWWII.pdf) · [PPTX](https://www.activision.com/cdn/research/MaterialAdvancesInWWII.pptx) · [PDF2](https://www.activision.com/cdn/research/siggraph_2018_opt.pdf) |
| 2024 | [Reflectometer Material Capture](https://research.activision.com/publications/2024/11/Reflectometer_Material_Capture) | 反射率采集 | [PDF](https://www.activision.com/cdn/research/Reflectometer_Material_Capture.pdf) |
| 2018 | [Real-World Measurements for Call of Duty: Advanced Warfare](https://research.activision.com/publications/archives/real-world-measurements-for-call-of-dutyadvanced-warfare) | 实测材质与光照 | [PDF](https://www.activision.com/cdn/research/Real_World_Measurements_for_Call_of_Duty_Advanced_Warfare.pdf) |

## 4.5–4.6 直接光、遮蔽和阴影

| 年份 | 研究入口 | 用途 | 原站附件 |
|---|---|---|---|
| 2017 | [Improved Culling for Tiled and Clustered Rendering in Call of Duty: Infinite Warfare](https://research.activision.com/publications/archives/improved-culling-for-tiled-and-clustered-rendering-in-call-of-dutyinfinite-warfare) | 分块与分簇剔除 | [PPTX](https://www.activision.com/cdn/research/2017_Sig_Improved_Culling_final.pptx) · [PDF](https://www.activision.com/cdn/research/2017_Sig_Improved_Culling_final.pdf) |
| 2021 | [Shadows of Cold War: A Scalable Approach to Shadowing](https://research.activision.com/publications/2021/10/shadows-of-cold-war--a-scalable-approach-to-shadowing) | 多尺度阴影 | [PPTX](https://www.activision.com/cdn/research/CWS.pptx) |
| 2016 | [Sparse Shadow Trees](https://research.activision.com/publications/archives/sparse-shadow-trees) | 稀疏阴影树 | [PPTX](https://www.activision.com/cdn/research/SparseShadowTree.pptx) · [PDF](https://www.activision.com/cdn/research/SparseShadowTree.pdf) |
| 2020 | [Raytraced Shadows in Call of Duty: Modern Warfare](https://research.activision.com/publications/2020-10/raytraced-shadows-in-call-of-duty--modern-warfare) | 光追阴影 | [PDF](https://www.activision.com/cdn/research/Raytraced_Shadows_in_Call_of_Duty_Modern_Warfare.pdf) |
| 2016 | [Practical Real-Time Strategies for Accurate Indirect Occlusion](https://research.activision.com/publications/archives/practical-real-time-strategies-for-accurate-indirect-occlusion) | 间接遮蔽讲座 | [PPTX](https://www.activision.com/cdn/research/s2016_pbs_activision_occlusion.pptx) |
| 2016 | [ATVI-TR-16-01: Practical Realtime Strategies for Accurate Indirect Occlusion](https://research.activision.com/publications/archives/atvi-tr-16-01practical-realtime-strategies-for-accurate-indirect-occlusion) | 间接遮蔽技术报告 | [PDF](https://www.activision.com/cdn/research/PracticalRealtimeStrategiesTRfinal.pdf) |
| 2020 | [ATVI-TR-19-01: Practical Real-Time Strategies for Accurate Indirect Occlusion](https://research.activision.com/publications/2020-03/practical-real-time-strategies-for-accurate-indirect-occlusion) | 间接遮蔽后续报告 | [PDF](https://www.activision.com/cdn/research/Practical_Real_Time_Strategies_for_Accurate_Indirect_Occlusion_NEW%20VERSION_COLOR.pdf) |

## 4.7、4.9–4.10 间接光、反射、体积和散射

| 年份 | 研究入口 | 用途 | 原站附件 |
|---|---|---|---|
| 2024 | [The Neural Light Grid: A Scalable Production-Ready Learned Irradiance Volume](https://research.activision.com/publications/2024/08/Neural_Light_Grid) | 神经光网格 | [PDF](https://www.activision.com/cdn/research/Neural_Light_Grid.pdf) · [PDF2](https://advances.realtimerendering.com/s2024/content/Iwanicki/Advances_SIGGRAPH_2024_Neural_LightGrid.pdf) · [PPTX](https://advances.realtimerendering.com/s2024/content/Iwanicki/Advances_SIGGRAPH_2024_Neural_LightGrid%20-%2029.07.pptx) |
| 2021 | [Large-Scale Global Illumination in Call of Duty](https://research.activision.com/publications/2021/09/large-scale-global-illumination-in-call-of-duty) | 大规模全局光照 | [PPTX](https://www.activision.com/cdn/research/Silvennoinen_SIGGRAPH2021_Advances_final.pptx) |
| 2020 | [Precomputed Lighting Advances in Call of Duty: Modern Warfare](https://research.activision.com/publications/2020-09/precomputed-lighting-advances-in-call-of-duty--modern-warfare) | 现代战争预计算光照 | [PPTX](https://www.activision.com/cdn/research/PPS_Sig20_V18_crop.pptx) |
| 2017 | [Precomputed lighting in Call Of Duty: Infinite Warfare](https://research.activision.com/publications/archives/precomputed-lighting-in-call-of-dutyinfinite-warfare) | 无限战争预计算光照 | [PPTX](https://www.activision.com/cdn/research/Precomputed_Lighting_in_CoD_IW.pptx) |
| 2021 | [Moving Basis Decomposition for Precomputed Light Transport](https://research.activision.com/publications/2021/09/moving-basis-decomposition-for-precomputed-light-transport) | 预计算光传输 | [PDF](https://www.activision.com/cdn/research/Moving_Basis_Decomposition_final.pdf) |
| 2024 | [Hemispherical Lighting Insights](https://research.activision.com/publications/2024/05/hemispherical-lighting-insights) | 半球光照 | [PDF](https://www.activision.com/cdn/research/HemiLighting-1.pdf) |
| 2024 | [ZH3: QUADRATIC ZONAL  HARMONICS](https://research.activision.com/publications/2024/05/ZH3_QUADRATIC_ZONAL_HARMONICS) | 二次带谐函数 | [PDF](https://www.activision.com/cdn/research/ZH3-Publication.pdf) · [PDF2](https://www.activision.com/cdn/research/ZH3-I3D-Presentation-Slides.pdf) |
| 2024 | [A Tighter Quantization Bound for the Spherical Harmonic Projection of Non-Negative Functions](https://research.activision.com/publications/2024/08/Tighter_Quantization_Bound_for_the_Spherical_Harmonic_Projection) | 球谐量化界 | [PDF](https://www.activision.com/cdn/research/Tighter_Quantization_Bound.pdf) |
| 2020 | [Deringing Spherical Harmonics](https://research.activision.com/publications/2020-03/deringing-spherical-harmonics) | 球谐去振铃 | [PDF](https://www.activision.com/cdn/research/Deringing_Spherical_Harmonics_PPS_V2.pdf) |
| 2017 | [Ambient Dice](https://research.activision.com/publications/archives/ambient-dice) | 方向光照表示 | [PDF](https://www.activision.com/cdn/research/ambient_dice_web.pdf) · [PPTX](https://www.activision.com/cdn/research/Ambient_Dice_EGSR_%20ATVI_Web_final.pptx) |
| 2016 | [Fast Filtering of Reflection Probes](https://research.activision.com/publications/archives/fast-filtering-of-reflection-probes) | 反射探针过滤 | [PDF](https://www.activision.com/cdn/research/paper_egsr.pdf) |
| 2020 | [ATVI-TR-19-02: Separable Subsurface Scattering: Expanded Technical Report](https://research.activision.com/publications/2020-03/separable-subsurface-scattering-expanded-technical-report) | 可分离次表面散射 | [PDF](https://www.activision.com/cdn/research/Separable_Subsurface_Scattering_Expanded_Technical_Report_NEW.pdf) |
| 2016 | [Volumetric Global Illumination at Treyarch](https://research.activision.com/publications/archives/volumetric-global-illumination-at-treyarch) | 体积全局光照 | [PPTX](https://www.activision.com/cdn/research/Volumetric_Global_Illumination_at_Treyarch.pptx) · [PDF](https://www.activision.com/cdn/research/Volumetric_Global_Illumination_at_Treyarch.pdf) |
| 2019 | [Impulse Responses for Precomputing Light from Volumetric Media](https://research.activision.com/publications/2019-07/impulse-responses-for-precomputing-light-from-volumetric-media) | 体积介质光照预计算 | [PDF](https://www.activision.com/cdn/research/Impulse-Volume-Baking-paper.pdf) |

## 4.8 世界几何

| 年份 | 研究入口 | 用途 | 原站附件 |
|---|---|---|---|
| 2021 | [Boots on the Ground: The Terrain of Call of Duty](https://research.activision.com/publications/2021/09/boots-on-the-ground--the-terrain-of-call-of-duty) | 地形 | [PPTX](https://www.activision.com/cdn/research/GDC21_Terrain_of_CoD.pptx) |
| 2024 | [Caldera: Advances in Real-Time Rendering](https://research.activision.com/publications/2024/07/Caldera-Advances-in-Real-Time-Rendering) | Caldera 数据集 | [数据](https://github.com/Activision/caldera) |

## 4.11–4.12 角色和透明

| 年份 | 研究入口 | 用途 | 原站附件 |
|---|---|---|---|
| 2017 | [Emotion Challenge: Building a New Photoreal Facial Performance Pipeline for Games](https://research.activision.com/publications/archives/emotion-challengebuilding-a-new-photoreal-facial-performance-pipeline-for-games) | 面部表演 | [PDF](https://www.activision.com/cdn/research/EC2017_abstract.pdf) · [PDF2](https://www.activision.com/cdn/research/EC2017_stills.pdf) |
| 2016 | [ATVI-TR-16-02: Practical Order Independent Transparency](https://research.activision.com/publications/archives/atvi-tr-16-02practical-order-independent-transparency) | 早期 OIT | [PDF](https://research.activision.com/content/dam/atvi/activision/atvi-touchui/research/tech-reports/docs/PracticalOIT.pdf) |
| 2026 | [ADAPTIVE VOXEL-BASED ORDER-INDEPENDENT TRANSPARENCY](https://research.activision.com/publications/2026/adaptive-voxel-based-order-independent-transparency) | 自适应体素 OIT | [PDF](https://www.activision.com/cdn/research/AVBOIT_SIG2025_MDROBOT-final.pdf) |

## 4.13–4.15 显示、时域与性能

| 年份 | 研究入口 | 用途 | 原站附件 |
|---|---|---|---|
| 2018 | [HDR in Call of Duty](https://research.activision.com/publications/archives/hdr-in-call-of-duty) | HDR 输出 | [PPTX](https://www.activision.com/cdn/research/HDR_in_Call_of_Duty.pptx) |
| 2020 | [Dynamic Temporal Antialiasing and Upsampling in Call of Duty](https://research.activision.com/publications/2020-03/dynamic-temporal-antialiasing-and-upsampling-in-call-of-duty) | 时域重建和上采样 | [PDF](https://www.activision.com/cdn/research/Dynamic_Temporal_Antialiasing_and_Upsampling_in_Call_of_Duty_v4.pdf) · [PPTX](https://www.activision.com/cdn/research/Dynamic_Temporal_Antialiasing_and_Upsampling_in_Call_of_Duty_v4..pptx) |
| 2016 | [Filmic SMAA: Sharp Morphological and Temporal Antialiasing](https://research.activision.com/publications/archives/filmic-smaasharp-morphological-and-temporal-antialiasing) | Filmic SMAA | [PPTX](https://www.activision.com/cdn/research/FilmicSMAAfinal.pptx) |
| 2020 | [Software-based Variable Rate Shading in Call of Duty: Modern Warfare](https://research.activision.com/publications/2020-09/software-based-variable-rate-shading-in-call-of-duty--modern-war) | 软件可变着色率 | [PPTX](https://www.activision.com/cdn/research/Sig20_VRS_final_final_DROBOT.pptx) |

## 离线生产参考

| 年份 | 研究入口 | 用途 | 原站附件 |
|---|---|---|---|
| 2020 | [The Design and Evolution of the UberBake Light Baking System](https://research.activision.com/publications/2020-09/the-design-and-evolution-of-the-uberbake-light-baking-system) | 烘焙系统 | [PDF](https://www.activision.com/cdn/research/The_design_and_evolution_of_the_UberBake_light_baking_system_FINAL.pdf) |
| 2020 | [Ray Guiding for Production Lightmap Baking](https://research.activision.com/publications/2020-01/ray-guiding-for-production-lightmap-baking) | 光图烘焙路径引导 | [PDF](https://www.activision.com/cdn/research/Ray_Guiding_for_production_Lightmap_Baking_author_final.pdf) · [PPTX](https://www.activision.com/cdn/research/ray_guiding_for_production_lightmap_baking_final.pptx) |

## 邻近项目，单独列出

| 年份 | 研究入口 | 用途 | 原站附件 |
|---|---|---|---|
| 2024 | [OPERATION UI CODE: OPTIMIZING THE UI’S CPU BOUND FRAMERATE IN CALL OF DUTY](https://research.activision.com/publications/2024/06/operation_-ui_-code) | UI 的 CPU 性能 | [视频](https://youtu.be/oCtAvkjJyHk) · [PDF](https://www.activision.com/cdn/research/2024REAC-ATVI-Simon-Eschbach-Optimizing-UI.pdf) |
| 2020 | [Controller to Display Latency in Call of Duty](https://research.activision.com/publications/2020-11/controller-to-display-latency-in-call-of-duty) | 输入到显示延迟 | [PDF](https://www.activision.com/cdn/research/Hogge_Akimitsu_Controller_to_display.pdf) |
| 2021 | [Model Collision: Balancing Speed and Size in Black Ops Cold War](https://research.activision.com/publications/2021/09/model-collision--balancing-speed-and-size-in-black-ops-cold-war) | 模型碰撞，非渲染几何 | [PPTX](https://www.activision.com/cdn/research/ModelCollision_Final.pptx) |
| 2018 | [Automated Testing in Call of Duty](https://research.activision.com/publications/archives/automated-testing-in-call-of-duty) | 自动化验证 | [PDF](https://www.activision.com/cdn/research/compass_digital_dragons_external.pdf) |
| 2020 | [Happy New Year From Activision Research](https://research.activision.com/publications/2020-01/happy-new-year-from-activision-central-tech) | 节日动画展示 | 见原页 |
