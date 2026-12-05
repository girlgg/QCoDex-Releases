#pragma once
#include "material_evidence.hpp"
#include <qcodex/diagnostics/failure.hpp>
namespace qcodex::asset_readers::ff24::native {
    /// @brief 只有核验通过的 D280 次级色层映射才请求当前网格的第二套 UV。
    inline constexpr std::string_view d280_secondary_colour_mapping_id = "ff24.native-d280-secondary-colour-layer";
    /// @brief 具备原 R50 权重的 PS0251 次级色层同样请求当前网格的第二套 UV。
    inline constexpr std::string_view ps0251_secondary_colour_mapping_id = "ff24.native-0251-secondary-colour-layer";
    /** @brief 为未登记材质恢复已核验的 FF24 8FC、81445E 和 B350 原生 World 阶段程序。
     * @note 同时核对原颜色与深度的完整 VS/PS 身份。各程序继续独立校验 World 引用、记录及原始输入。
     */
    void assign_verified_world_programs(MaterialTechset &);
    /** @brief 返回已解释的原生 color PS 身份；不表示 VS、prepass、记录或绘制输入已准备。
     * @return 借用静态程序声明的摘要；未识别时为空，不根据显示标签推断来源身份。
     */
    std::optional<std::string_view> recognized_material_program(const MaterialSnapshot &);
    /** @brief 独立资格化 World 程序基础层的原字段与原图；不含运行期页表、天气或屏幕替换。 */
    struct NativeWorldLocalInputs {
        /// @brief 依次保存原 C0/C4/C12/C16/C36 的四个 u32，保留位字段与原浮点表示。
        std::array<std::uint32_t, 4> surface, coefficients, tint, uv_control, controls;
        /// @brief 按 R0/R4/R38 排列的图像槽；关闭的颜色/法线分支为空，R38 由各自资格函数强制要求。
        std::array<std::optional<std::uint32_t>, 3> images;
        /// @brief C36.bit7 的真实前置颜色图；基础层单独输出不制造其下游 COLOR 消费者。
        std::optional<std::uint32_t> colour_preload;
        /// @brief 自身 C0.bit9 启用的原 R30 染色遮罩；与 Source30 运行期缓冲区分开。
        std::optional<std::uint32_t> colour_tint_mask;
        /// @brief C36.y 的原位 alternate 前置声明；不表示其帧标量或输出已经执行。
        std::optional<std::uint32_t> alternate_preload;
        std::optional<std::array<std::uint32_t, 4>> alternate_words;
        /// @brief 自身已核局部发光的原 C8 字与真 R8；不包含原生传感、曝光或帧模式。
        std::optional<std::array<std::uint32_t, 4>> emission_words;
        std::optional<MaterialEmission> intrinsic_emission;
    };
    /** @brief 独立核对 PS95e/VS9d28、opaque pre0、30C/32T/644B 和显式 World 参考请求。
     * @note 仅接受自身已证的静态基础层；缺少的 World 颜色/额外框架或原生帧输入不以默认值补足。
     */
    bool native_world95e_inputs(const MaterialSnapshot &, NativeWorldLocalInputs &, diagnostics::Failure &);
    /** @brief 独立核验 95E 的静止 C8/R8 固有发光和同职责文件局部输入。
     * @note 仅原 C0=01e00870/C36y0 的关闭曝光域，不填原 sensor、clock 或 native gain。
     */
    bool native_world95e_intrinsic_inputs(const MaterialSnapshot &, NativeWorldLocalInputs &, diagnostics::Failure &);
    /** @brief 独立核对 PS8fc/VS1a7e、9C/11T/224B 和自身无资源预通道。
     * @note 分支分别准备 R0/R4/R38、原 R30 遮罩及 C8/R8 局部发光；实际 World 文件几何及参考请求由顶点链另核。
     */
    bool native_world8fc_inputs(const MaterialSnapshot &, NativeWorldLocalInputs &, diagnostics::Failure &);
    /** @brief 独立核对 PS3fd/VS112、32C/32T/676B 和原生 opaque pre0 声明。
     * @note 只准备自身静态基础层及真实预载；不供应 C36.y19 的帧前缀或原生 World 页表。
     */
    bool native_world3fd_inputs(const MaterialSnapshot &, NativeWorldLocalInputs &, diagnostics::Failure &);
    /** @brief 各自核验的 World 覆盖率原图；R12 的实际像素与响应下界由独立绑定阶段复核。 */
    struct NativeWorldCoverageInputs {
        NativeWorldLocalInputs base;
        /// @brief 原材质 R12 图像槽；不是 Appearance 图像索引，不由历史像素摘要授权。
        std::uint32_t coverage_image = 0;
    };
    /** @brief 核对 2B24 自身四 stage、9C/11T/224B、固定阈值预通道及 World 文件请求。
     * @note 只准备真实 R0/R4/R12/R38；Source37 原图、逐 mesh 参考 N/T/UV 与完整 WorldRef 分别核验。
     */
    bool native_world2b24_inputs(const MaterialSnapshot &, NativeWorldCoverageInputs &, diagnostics::Failure &);
    /** @brief 核对 F4A8/1E96、自身六 pass、9C/11T/224B、静态文件输入与单 MRT 输出。
     * @note 原 VS 无 COLOR；覆盖正界和本次全部上传 BC4 mip 由独立绑定链复核，曝光为明确工作台 E 倍率。
     */
    bool native_worldf4a8_inputs(const MaterialSnapshot &, NativeWorldCoverageInputs &, diagnostics::Failure &);
    /** @brief 独立核验 FA19/2EAB 的六 pass、30C/32T/644B 和文件单位覆盖双 MRT 域。
     * @note 真 R0/R4/R38 与 Source33 分别准备；单位覆盖来自自身文件分支及独立缺色参考权限，不读取伪 R12 或帧行。
     */
    bool native_worldfa19_inputs(const MaterialSnapshot &, NativeWorldLocalInputs &, diagnostics::Failure &);
    /** @brief 独立核验 6BD6/2EAB 的六 pass、30C/32T/644B 与文件局部普通响应。
     * @note 原 R12 所有实际上传 mip 的正界与 Surface 缺色参考权限分别核验；不供应原生当前帧或 draw 记录。
     */
    bool native_world6bd6_inputs(const MaterialSnapshot &, NativeWorldCoverageInputs &, diagnostics::Failure &);
    /** @brief 独立核对 CF85/34DB、六 pass、32C/32T/676B 与明确 World 文件局部响应。
     * @note 原 COLOR.x 为 byte3；本次 R12 所有上传 mip 的覆盖正界与缺流参考权限分别核验。
     */
    bool native_worldcf85_inputs(const MaterialSnapshot &, NativeWorldCoverageInputs &, diagnostics::Failure &);
    /** @brief 独立核对 803A/2EAB、30C/32T/644B、无 pre0 与自身 scalar 双源普通输出。
     * @note 文件局部 R12 覆盖平方与真实各 mip 正界另由绑定链核验；不提供原生最终 RGB 或帧替换。
     */
    bool native_world803a_inputs(const MaterialSnapshot &, NativeWorldCoverageInputs &, diagnostics::Failure &);
    /** @brief 独立核验 583B/2EAB、30C/32T/644B、无 pre0 和明确 World 文件请求。
     * @note 仅自身单层域可准备；活动 normal0 层及原生最终 RGB 可见性另保留真实边界。
     */
    bool native_world583b_inputs(const MaterialSnapshot &, NativeWorldCoverageInputs &, diagnostics::Failure &);
    /** @brief 核对 FE11 自身文件局部 RGB、原 d2e633/d1ee 预通道及独立 World v2 权限。
     * @note R12 恒一与原 fast 有效定义域共同证明参考深度保留；实际 Source31/37 前读不由元数据替代。
     */
    bool native_worldfe11_inputs(const MaterialSnapshot &, NativeWorldCoverageInputs &, diagnostics::Failure &);
    /** @brief 已核 World 单层光学原字与原图；各自完整来源资格、局部覆盖及像素下界独立检查。 */
    struct NativeWorldOpticalInputs {
        NativeWorldLocalInputs base;
        /// @brief 原 C8 的吸收色 / 厚度位域；发光关闭不表示该原字未被使用。
        std::array<std::uint32_t, 4> absorption_words;
        /// @brief 材质 R34 原图槽，命名空间独立于 codeImages[34]。
        std::uint32_t absorption_image = 0;
        /// @brief D5BFC4 自身 R12 覆盖图；缺席不改变 7F9D 原始读取与绑定。
        std::optional<std::uint32_t> coverage_image;
        /// @brief 8C3A 已启用的原 R27 前读；与 R50 权重图、R29 alternate 图分开保留。
        std::optional<std::uint32_t> sensor_preload;
    };
    /** @brief 独立核对 4FC1/24B5、六 pass、30C/36T/660B 与明确 World 文件局部光学域。
     * @note 自身 RGB loss 先平方覆盖；单位文件覆盖和本次 Source33 实际正界另核。
     */
    bool native_world4fc1_inputs(const MaterialSnapshot &, NativeWorldOpticalInputs &, diagnostics::Failure &);
    /** @brief 独立核验 976C/59DE、30C/36T/660B、无 pre0 和显式 World 文件光学请求。
     * @note 原 R0/R4/R34/R38 与 Source33 均须本次准备；单位文件覆盖、R0 alpha 和光学 loss 下界另核。
     */
    bool native_world976c_inputs(const MaterialSnapshot &, NativeWorldOpticalInputs &, diagnostics::Failure &);
    /** @brief 核对 E137 自身双面单层 RGB 双源来源；原 R38 导入保留完整高位键。
     * @note 实际 UNORM 图像域与原生载荷在绑定本次 ImageData 后核验，未请求元数据不授予像素。
     */
    bool native_worlde137_inputs(const MaterialSnapshot &, NativeWorldOpticalInputs &, diagnostics::Failure &);
    /** @brief 独立核验 631C/1A923、32C/36T/692B 与自身 RGB 双源普通输出。
     * @note 仅明确 World 文件局部请求可用；实际 R0 alpha、单位文件覆盖和 Source33 下界由准备链另核。
     */
    bool native_world631c_inputs(const MaterialSnapshot &, NativeWorldOpticalInputs &, diagnostics::Failure &);
    /** @brief 核对 6E49/50D4 自身 30C/36T/660B 与无 pre0 的原始光学来源。
     * @note 只授予已请求的文件局部响应；实际原图 alpha、几何覆盖和 Source33 下界分别由后续准备核验。
     */
    bool native_world6e49_inputs(const MaterialSnapshot &, NativeWorldOpticalInputs &, diagnostics::Failure &);
    /** @brief 核对 3511/50D4 自身六 pass、无 pre0 与30C/36T/660B文件局部光学域。
     * @note 原单位文件覆盖和本次 Source33 像素正界在后续准备分别核验，不代替完整原生帧。
     */
    bool native_world3511_inputs(const MaterialSnapshot &, NativeWorldOpticalInputs &, diagnostics::Failure &);
    /** @brief 核对自身 PS/VS、692B 记录、无 pre0 与原始光学输入；不授予传感器或原生场景值。 */
    bool native_world7f9d_inputs(const MaterialSnapshot &, NativeWorldOpticalInputs &, diagnostics::Failure &);
    /** @brief 独立核验 D5BFC4/50d4、660B 和局部光学输入；R12 选定像素及局部 loss 下界由绑定链再核。
     * @note 不给两段外部覆盖替换或 Source55 后期场景输入默认；不宣称完整原生普通 discard 等价。
     */
    bool native_worldd5bfc4_inputs(const MaterialSnapshot &, NativeWorldOpticalInputs &, diagnostics::Failure &);
    /** @brief 独立核验 F0DF/2eab 的文件局部薄层；单位颜色覆盖与真实 LUT 光学下界由准备链检查。
     * @note 两份原 C8 同时拥有吸收、厚度与自身启用的 intrinsic E；不提供原生帧或 gain 默认值。
     */
    bool native_worldf0df_inputs(const MaterialSnapshot &, NativeWorldOpticalInputs &, diagnostics::Failure &);
    /** @brief 核对 8C3A 自身单层、真实 R27/R29 前读和显式 World 缺色参考请求。
     * @note 原 C78/C79 运行期 varying 仅属原生环境服务，不以默认值替代；普通 RGB loss 下界由实际 LUT 复核。
     */
    bool native_world8c3a_inputs(const MaterialSnapshot &, NativeWorldOpticalInputs &, diagnostics::Failure &);
    /** @brief 独立核对 B167/59DE、无资源的预PS7D2058及预VSE28F身份、30C/36T/660B单层 opaque 域。
     * @note 真 R8/C8 发光和 R34/R38 吸收背光均保留；当前两级原生曝光位关闭不授予帧默认值。
     */
    bool native_worldb167_inputs(const MaterialSnapshot &, NativeWorldOpticalInputs &, diagnostics::Failure &);
    /** @brief 核对 E7F5 自身 opaque 单层、普通 Fresnel、吸收背光及真实 R29/R34 声明。
     * @note 原 R34 导入在实际来源准备中解析，不由未选中的旧快照推测格式、像素或歧义。
     */
    bool native_worlde7f5_inputs(const MaterialSnapshot &, NativeWorldOpticalInputs &, diagnostics::Failure &);
    /** @brief 准备 D0C9/VS1568 与自身双面 pre0 的676B文件基础层；不借其它 World PS 资格。
     * @note 仅明确 World source-local 请求可用；原生 cb3[7]/[6] 环境链不由此请求供应。
     */
    bool native_worldd0c9_inputs(const MaterialSnapshot &, NativeWorldLocalInputs &, diagnostics::Failure &);
    /** @brief 准备 7DF5 自身30C/36T/660B静态基础层及原图；不授予活动后层或原生当前帧能力。 */
    bool native_world7df5_inputs(const MaterialSnapshot &, NativeWorldLocalInputs &, diagnostics::Failure &);
    /** @brief 独立核验 D2D/e0aa 与双面 26502/e28f 的六个静态基础来源及全部启用原图。
     * @note 不供应 masked prepass、实际层、发光、角度增益或原生帧/屏幕输入。
     */
    bool native_worldd2d_inputs(const MaterialSnapshot &, NativeWorldLocalInputs &, diagnostics::Failure &);
    /** @brief D2D 自身 masked 文件域；原 Source31 顶点准备由实际 Surface 链另核。 */
    struct NativeWorldD2DMaskedInputs {
        NativeWorldLocalInputs base;
        std::uint32_t mask_image = 0;
    };
    /** @brief 独立核验 dd5/d1ee、固定阈值和原 R12；不授权另三件帧依赖 masked 来源。 */
    bool native_worldd2d_masked_inputs(const MaterialSnapshot &, NativeWorldD2DMaskedInputs &, diagnostics::Failure &);
    /** @brief 已核 World 局部层值；各自资格函数独立解释原文件记录与图像。 */
    struct NativeWorldLayer {
        std::array<std::uint32_t, 4> surface, coefficients, tint, uv_control;
        /// @brief 原分支关闭的图像不生成引用；每个活动图像必须实际绑定并上传。
        std::array<std::optional<std::uint32_t>, 3> images;
        /// @brief 自身 bit8 的原位曲线图及 bit7 的连续权重遮罩；不与染色图或运行期 Source 混用。
        std::optional<std::uint32_t> weight_curve, weight_mask;
        /// @brief 已核验的层发光图槽及原系数字，仅存在于发光分支启用的层。
        struct IntrinsicEmission {
            std::uint32_t image;
            std::array<std::uint32_t, 4> words;
        };
        std::optional<IntrinsicEmission> intrinsic_emission;
    };
    /** @brief 已核 World 局部层值；每个调用方独立核验来源权限，不含原生页表或当前 flags。 */
    struct NativeWorldLayeredInputs {
        NativeWorldLocalInputs base;
        std::array<NativeWorldLayer, 3> layers;
        std::uint32_t layer_count = 1;
    };
    /** @brief 核验原控制、静态 UV、全部活动原图及独立 World 缺颜色流参考权限。 */
    bool native_world95e_layered_inputs(const MaterialSnapshot &, NativeWorldLayeredInputs &, diagnostics::Failure &);
    /** @brief 独立核验 432D/1a7e、364B、无资源 prepass 与两层同主 UV 输入。
     * @note 原权重与两个 dot2 框架均为自身 literal；不读取或授予 World 颜色、NF 或当前原生页。
     */
    bool native_world432d_inputs(const MaterialSnapshot &, NativeWorldLayeredInputs &, diagnostics::Failure &);
    /** @brief 独立核验 A02F/6446、360B、原 prepass 与两层真输入；不授予 COLOR 或实例默认值。 */
    bool native_worlda02f_inputs(const MaterialSnapshot &, NativeWorldLayeredInputs &, diagnostics::Failure &);
    /** @brief 独立核验 81445E/0610 的23C/24T/500B及三个真实文件层；不发布缺席 C3 或帧默认值。 */
    bool native_world81445_inputs(const MaterialSnapshot &, NativeWorldLayeredInputs &, diagnostics::Failure &);
    /** @brief B350 自身两层的原字与原图；R31 染色由该资格解释，不提供实例或原生帧默认值。 */
    struct NativeWorldB350Inputs {
        NativeWorldLayeredInputs layers;
        std::optional<std::uint32_t> layer_tint_mask;
    };
    /** @brief 独立核验 B350/6870、360B、原 prepass 与静态两层全部输入；顶点真颜色/变换平面另行准备。 */
    bool native_worldb350_inputs(const MaterialSnapshot &, NativeWorldB350Inputs &, diagnostics::Failure &);
    /** @brief 独立核验 PS3fd/VS11263 的静态 colour2/normal4 两层、R50 权重与缺颜色流参考权限。 */
    bool native_world3fd_layered_inputs(const MaterialSnapshot &, NativeWorldLayeredInputs &, diagnostics::Failure &);
    /** @brief 独立核对 7DF5 自身两次 colour0/normal0、真实 R50 权重及文件缺颜色参考请求。 */
    bool native_world7df5_layered_inputs(const MaterialSnapshot &, NativeWorldLayeredInputs &, diagnostics::Failure &);
    /** @brief D591 自身8C/7T文件输入，实例pose与原顶点帧另按实际World来源准备。 */
    struct NativeWorldD591Inputs {
        MaterialEyeConfiguration configuration;
        std::array<std::uint32_t, 4> tint_words{}, emission_words{};
        /// @brief 原R0/R4/R8与原生前读R27/R29；原R28/R50未消费，不伪造槽。
        std::array<std::uint32_t, 5> images{};
    };
    /** @brief 独立核对 D591/0430、192B、完整args和显式文件pose请求，不授予当前native索引。 */
    bool native_worldd591_inputs(const MaterialSnapshot &, NativeWorldD591Inputs &, diagnostics::Failure &);
    /** @brief compact 眼睛自己的原始材质输入；只在完整 PS/VS、深度和 source80 资格通过后发布。 */
    struct NativeCompactEyeInputs {
        /// @brief resource83、resource8 与 resource36 的四个原始 u32；不重建原生帧实例数据。
        std::array<std::uint32_t, 4> tint_words, emission_words, controls;
        /// @brief compact PS 无条件在 iris UV 读取的原 resource8 图像槽。
        std::uint32_t emission_image = 0;
    };
    /** @brief 独立核对 PS8dd/VS03e 的 6/8/164B 记录、7/48 参数组和 source80 声明。 */
    bool native_compact_eye_primary_material(const MaterialSnapshot &);
    /// @brief 对正在生成的 compact 候选核对同一完整来源资格。
    bool native_compact_eye_primary_material(const MaterialSnapshot &, const MaterialAdmission &);
    /** @brief 读取 compact 眼睛自身原字和活动发光图；失败时不发布部分 output。
     * @note 不观察或伪造原生实例轴、动态瞳孔、当前曝光或后期场景数据。
     */
    bool native_compact_eye_primary_inputs(
        const MaterialSnapshot &, NativeCompactEyeInputs &output, diagnostics::Failure &failure);
    /** @brief 核对 FF24 非 compact 眼睛自身 PS224/VS756、8/8/196B 记录与 source80 声明。
     * @note 沿用已核眼睛与深度准入；不扩大到 compact 程序或原生实例、场景输入。
     */
    bool native_eye_primary_material(const MaterialSnapshot &);
    /// @brief 对正在生成的眼睛候选核对同一来源资格。
    bool native_eye_primary_material(const MaterialSnapshot &, const MaterialAdmission &);
    /// @brief 读取非 compact 眼睛 resource83 的原始四个 u32 系数，保留原生字节解码顺序。
    bool native_eye_tint_words(
        const MaterialSnapshot &, std::array<std::uint32_t, 4> &output, diagnostics::Failure &failure);
    /** @brief 按每个已接入主灯核的独立 PS/VS、technique、记录布局和输入条件核验原始材质。
     * @note 共享数学仅在各程序已核验的输入边界复用，不由记录计数推断程序身份。
     * @note 此选择不证明原生场景灯、SH、lamp width/cap 或动态材质覆盖已恢复。
     * @return 符合某个已接入主灯核的独立来源条件时返回 true。
     */
    bool native_primary_light_material(const MaterialSnapshot &);
    /// @brief 对正在生成的候选核对同一 profile，避免复制原始 shader/材质载荷。
    bool native_primary_light_material(const MaterialSnapshot &, const MaterialAdmission &);
    /** @brief 读取 PS1b72 原 C36.bit31 启用且 bit30 未关闭的 R61 预读槽。
     * @param[out] output 成功时接收 packet+644 的原图槽；其他程序或未启用时为空。
     * @note 图像准备独立于显式无外部屏幕服务策略，不创建逐绘制索引或宣称原生采样器执行已恢复。
     */
    bool native_primary_screen_mask_image(
        const MaterialSnapshot &, std::optional<std::uint32_t> &output, diagnostics::Failure &failure);
    /// @brief 按独立 profile 的 texture 起点返回 resource4 蓝通道图像槽；未启用 surface0 bit5 时为空。
    bool native_primary_occlusion_image(const MaterialSnapshot &,
        std::optional<std::uint32_t> &operation_output,
        diagnostics::Failure &operation_failure);
    /** @brief 读取已核主灯 profile 的 resource4 原始角度系数与各自 resource38 预载图像。
     * @note 即使 surface0 bit21 选择常数，原 PS 的启用预载仍保留，不按像素结果猜测来源缺席。
     */
    bool native_primary_angular_inputs(const MaterialSnapshot &,
        std::array<std::uint32_t, 4> &operation_words,
        std::optional<std::uint32_t> &operation_image,
        diagnostics::Failure &operation_failure);
    /** @brief PS538 自身普通表面的原字与双方向输入；未知帧权重不在此结构中补值。 */
    struct NativeScopeAnisotropicInputs {
        /// @brief C0/C4/C8/C12/C16/C36 原始四字，不以参数默认值替代来源字节。
        std::array<std::uint32_t, 4> surface, coefficients, optical, tint, uv_control, controls;
        /// @brief C37/C38 原位四字；不是其它各向异性程序的资格别名。
        std::array<std::array<std::uint32_t, 4>, 2> anisotropy;
        /// @brief C64/C78/C79 原字保留，不能据此供应未知 cb3[7] 或 cb3[255].y。
        std::array<std::array<std::uint32_t, 4>, 3> vertex_controls;
        /// @brief 自身 R0/R4/R12/R38/R52 槽编号；不按显示名称选择替代图像。
        std::uint32_t colour_image = 0, normal_image = 0, opacity_image = 0, angular_image = 0, direction_image = 0;
    };
    /// @brief 独立核对 PS538/VS92e、34C/34T/716B、原预载与完整颜色通道；失败不发布部分输出。
    bool native_scope_anisotropic_inputs(
        const MaterialSnapshot &, NativeScopeAnisotropicInputs &output, diagnostics::Failure &failure);
    /// @brief 按 PS95eb/VS855、0C/2T/44B 与原生 ZERO/SRC_COLOR 状态读取独立眼距图像配置。
    bool native_scope_colour_inputs(
        const MaterialSnapshot &, MaterialScopeConfiguration &output, diagnostics::Failure &failure);
    /** @brief 各自完整武器光学程序的原位输入；不包含原生帧常量或采样默认值。 */
    struct NativeWeaponOpticalInputs {
        /// @brief C0、C4、C8、C12、C16、C36 原始四字；不以 host 投影替代 shader 解码。
        std::array<std::uint32_t, 4> surface, coefficients, optical, tint, uv_control, controls;
        /// @brief C64 原字；保留来源，不解释为工作台灯或当前帧参数。
        std::array<std::uint32_t, 4> source_control;
        /// @brief 仅自身 b26 读取的 C37/C38；镜片程序不创建这些字段的来源。
        std::optional<std::array<std::array<std::uint32_t, 4>, 2>> anisotropy;
        /// @brief 仅自身镜片 VS 读取的 C78/C79；不据此重建未知 cb3[7]。
        std::optional<std::array<std::array<std::uint32_t, 4>, 2>> vertex_control;
        /// @brief 原 R34/R38 与可选 R52 的实际图像槽；R38 预载独立于像素内容保留。
        std::uint32_t absorption_image = 0, angular_image = 0;
        std::optional<std::uint32_t> anisotropy_image;
        /// @brief 镜片 PS/VS 原 cb3[255] 的独立分量；不是提供方已观察到的 float 值。
        std::optional<std::uint32_t> frame_weight_component;
        /// @brief 原 bit12 和有限半字对仍可能进入 source34 正值采样分支。
        bool film_sampling = false;
        /// @brief 仅自身 PS211 固定 front-only 且不读 cb255；不是工作台背向或帧参数。
        bool front_only_lens = false;
    };
    /// @brief 按各自完整 PS/VS、无预通道、记录、原字和实际图槽核验；不授予帧能力。
    bool native_weapon_optical_material(const MaterialSnapshot &);
    /// @brief 仅自身原字可能启用薄膜时请求真实 source34，不借其它程序的采样资格。
    bool native_weapon_optical_film_material(const MaterialSnapshot &);
    /// @brief 全部来源资格通过后发布完整原位输入；失败不发布部分 output。
    bool native_weapon_optical_inputs(
        const MaterialSnapshot &, NativeWeaponOpticalInputs &output, diagnostics::Failure &failure);
    /** @brief PS77c 自身两套独立表面的原位输入；不把 native cb3[255].x 当作材质常量。 */
    struct NativeWeaponTwoSurfaceInputs {
        /// @brief C0/1、C4/5、C8/9、C12/13、C16/17 原字；保留两表面不同的乘加次序。
        std::array<std::array<std::uint32_t, 4>, 2> surfaces, coefficients, optical, tints, uv_controls;
        /// @brief C36/C64/C78/C79 原字；保存来源，不由这些字段制造未知帧值。
        std::array<std::uint32_t, 4> controls, source_control;
        std::array<std::array<std::uint32_t, 4>, 2> vertex_control;
        /// @brief R0/1、R4/5、R38/39 和启用 R35 的图槽；未启用 R34 不请求像素。
        std::array<std::uint32_t, 2> colour_images, normal_images, angular_images;
        std::uint32_t absorption_image = 0;
        /// @brief 原 bit12 和半字对决定的 source34 需求；不是预览 selector。
        bool film_sampling = false;
    };
    /// @brief 核验完整 PS/VS、pass、原字与真实图槽；失败不发布部分输入。
    bool native_weapon_two_surface_inputs(
        const MaterialSnapshot &, NativeWeaponTwoSurfaceInputs &, diagnostics::Failure &);
    /** @brief PSdafc 自身四条高度曲线及第三层光学的原位输入；不包含原生实例行或帧值。 */
    struct NativeWeaponHeightOpticalInputs {
        /// @brief 分别保存 C0..3、C4..7、C8..11、C12..15、C16..19；保留未启用原字。
        std::array<std::array<std::uint32_t, 4>, 4> surfaces, coefficients, optical, tints, uv_controls;
        /// @brief C36/C64 原字；当前原生 draw 与场景替换仍由独立边界报告。
        std::array<std::uint32_t, 4> controls, source_control;
        /// @brief 自身 R0/R4/R34/R38/R51/R41/R11 的图像槽；高度图预载不因当前权重小而省略。
        std::uint32_t colour_image = 0, normal_image = 0, absorption_image = 0, angular_image = 0;
        std::uint32_t height_image = 0, layer_angular_image = 0, layer_emission_image = 0;
    };
    /// @brief 只在全部来源资格通过后发布输入；此读取不授予任何参考实例或时间能力。
    bool native_weapon_height_optical_inputs(
        const MaterialSnapshot &, NativeWeaponHeightOpticalInputs &output, diagnostics::Failure &failure);
    /** @brief 两个独立人物传输程序的完整原位输入；不包含工作台推测的帧采样状态。 */
    struct NativeLayeredTransmissionInputs {
        /// @brief 分别对应 resource0..3、4..7、8..11、12..15、16..19 的原始四字。
        std::array<std::array<std::uint32_t, 4>, 4> surfaces, coefficients, optical, tints, uv_controls;
        /// @brief 原生 source-local 分支仍预载的角度图，以及实际 bit10 启用的吸收图。
        std::array<std::optional<std::uint32_t>, 4> angular_images, absorption_images;
        /// @brief resource36 原始控制字；不把这些字当作当前帧或覆盖请求。
        std::array<std::uint32_t, 4> controls;
        /// @brief 实际作者角速度或滚动速度非零时，独立要求明确的工作台秒值。
        bool animated_uv = false;
        /// @brief 至少一个实际 bit12 的原始半字对非零，可能进入 source34 的原有正值采样分支。
        bool film_sampling = false;
    };
    /** @brief 独立核对 DDBD/C629 的完整 PS/VS、30/32 常量布局、tech24 和已实现源分支。 */
    bool native_layered_transmission_material(const MaterialSnapshot &);
    /// @brief 仅实际作者薄膜标量可能非零时声明 source34 准备需求，不为关闭分支添加采样诊断。
    bool native_layered_transmission_film_material(const MaterialSnapshot &);
    /** @brief 仅在全部声明、原字、图槽和有限数值资格通过后发布 output。 */
    bool native_layered_transmission_inputs(
        const MaterialSnapshot &, NativeLayeredTransmissionInputs &output, diagnostics::Failure &failure);
    /** @brief PSf65c 自身不透明吸收与薄膜层原字；不包含运行期采样状态。 */
    struct NativeAbsorptionFilmInputs {
        /// @brief 基础层和第一层各自 resource0/1、4/5、8/9、12/13、16/17 的四个原字。
        std::array<std::array<std::uint32_t, 4>, 2> surfaces, coefficients, optical, tints, uv_controls;
        /// @brief 两层实际预载的角度图以及原 bit10 启用的第一层吸收图。
        std::array<std::uint32_t, 2> angular_images;
        std::uint32_t absorption_image = 0;
        /// @brief 原 bit12 半字对可能非零时要求 source34；不解释为已知采样状态。
        bool film_sampling = false;
    };
    /// @brief 独立核验 PSf65c/VSce2、30C/37T/664B、opaque 预通道及当前已证静态层域。
    bool native_absorption_film_material(const MaterialSnapshot &);
    /// @brief 仅实际薄膜系数可能非零时请求原 source34。
    bool native_absorption_film_sampling_material(const MaterialSnapshot &);
    /// @brief 原字、原图槽和有限数值全部通过后才发布 output。
    bool native_absorption_film_inputs(
        const MaterialSnapshot &, NativeAbsorptionFilmInputs &output, diagnostics::Failure &failure);
    /** @brief 已核层响应的原始输入；数组顺序分别对应固定 resource，不是推测的母材质字段。 */
    struct NativeLayeredPrimaryInputs {
        /// @brief resource5..7 的完整四个 u32；包括原字节 smoothness/reflectance/normal 与角度系数。
        std::array<std::array<std::uint32_t, 4>, 3> coefficients;
        /// @brief resource12..15 原始 tint 字；颜色字节乘法与平方在着色算法中保留原顺序。
        std::array<std::array<std::uint32_t, 4>, 4> tints;
        /// @brief resource16 的原始 UV 控制字；所需工作台时间由绑定阶段独立提供，不解释为原生帧时钟。
        std::array<std::uint32_t, 4> base_uv_control;
        /// @brief 各实际启用层的 resource39..41 预载槽；系数为零仍保留原生预载及来源检查。
        std::array<std::optional<std::uint32_t>, 3> angular_images;
        /// @brief 活动层是否读取原生次级 UV / 法线框架；启用时须由绑定阶段核独立缺流请求。
        bool secondary_frame = false;
        /// @brief 原色程序是否启用已核的一对主灯粗糙度响应。
        bool dual_roughness = false;
    };
    /** @brief 从已核静态层 profile 读取完整原字和启用预载；仅全部成功时发布 output。 */
    bool native_layered_primary_inputs(
        const MaterialSnapshot &, NativeLayeredPrimaryInputs &output, diagnostics::Failure &failure);
    /** @brief PSd886 自身方向图和 resource37 原字；不表示已恢复原生切线插值或场景照明。 */
    struct NativeAnisotropicPrimaryInputs {
        /// @brief resource37 的四个原始 u32；前两项是原 float32 强度与法线偏移系数。
        std::array<std::uint32_t, 4> words;
        /// @brief resource52 原始方向 / 强度 / 法线偏移图像槽，成功时有效。
        std::uint32_t image = 0;
    };
    /** @brief 核对自身完整布局和活动层后读取方向输入；失败不发布部分 output。 */
    bool native_anisotropic_primary_inputs(
        const MaterialSnapshot &, NativeAnisotropicPrimaryInputs &output, diagnostics::Failure &failure);
    /** @brief 已独立核验的高度控制字及当前可证明的转换域。
     * @note 不包含实例默认行、当前原生时钟或替代的溢出转换值。
     */
    struct NativeHeightVariantInputs {
        /// @brief resource36 原始四字；最终发光曝光仍由 y.bit0 选择。
        std::array<std::uint32_t, 4> controls;
        /// @brief 自身 PS 是否对法线 z 使用光栅正反面符号。
        bool face_oriented;
        /// @brief 完整饱和 ramp 的整数转换是否属于当前已核的充分资格域。
        bool integer_power_qualified;
    };
    /// @brief 读取自身高度程序资格和转换域；不将未证明的高次幂转换当作 0。
    bool native_height_variant_inputs(
        const MaterialSnapshot &, NativeHeightVariantInputs &output, diagnostics::Failure &failure);
    /** @brief 核对 BF 自身完整 PS/VS、652B 记录、预通道及 codeImages[34] 声明。 */
    bool native_height_thin_film_material(const MaterialSnapshot &);
    /** @brief 读取 BF 基础层和第一层各自 resource8/9 的原字，不补造原生采样状态。 */
    bool native_height_thin_film_words(
        const MaterialSnapshot &, std::array<std::array<std::uint32_t, 4>, 2> &output, diagnostics::Failure &failure);
    /** @brief 独立人物发光 profile 的原字与实际启用图像；不存在的字段保持空值。 */
    struct NativeEmissionPrimaryInputs {
        /// @brief resource108 的增益 / 原标志和 resource36 的独立最终曝光控制。
        std::array<std::uint32_t, 4> extra_controls, surface_controls;
        /// @brief 第一、第二层 resource110/114 染色；第二层只在自身启用时存在。
        std::array<std::optional<std::array<std::uint32_t, 4>>, 2> tints;
        /// @brief 仅 PSc52d 活动动态 UV 使用的 resource111/112；不为 PS57dc 伪造原字。
        std::optional<std::array<std::uint32_t, 4>> animated_transform, animated_waves;
        /// @brief 仅 PS57dc 声明的 resource109 扰动控制。
        std::optional<std::array<std::uint32_t, 4>> disturbance_controls;
        /// @brief 原 PS 无条件读取的 resource94 遮罩。
        std::uint32_t mask_image = 0;
        /// @brief 两个实际活动层的 resource96/97 和 PS57dc 的 resource95 原图。
        std::array<std::optional<std::uint32_t>, 2> emission_images;
        std::optional<std::uint32_t> disturbance_image;
    };
    /// @brief 按自身 PS/VS/记录读取已核发光输入；成功后才发布完整 output，不补时间、曝光或像素。
    bool native_emission_primary_inputs(
        const MaterialSnapshot &, NativeEmissionPrimaryInputs &output, diagnostics::Failure &failure);
    /** @brief 自身启用的额外发光原字与原图槽；未消费的层不发布伪造来源。 */
    struct NativeGaExtraInputs {
        /// @brief C108 原始控制；C36 的最终曝光仍由外层原字独立保存。
        std::array<std::uint32_t, 4> controls;
        /// @brief 仅原 first-animation / disturbance 分支实际启用时存在。
        std::optional<std::array<std::uint32_t, 4>> transform, waves, disturbance;
        /// @brief 原活动层自己的 C110/114 染色和 C113/117 曲线字。
        std::array<std::optional<std::array<std::uint32_t, 4>>, 2> tints, curves;
        /// @brief 原 R96/97、R99/100；每个实际来源和 lease 由既有图像准备链保存。
        std::array<std::optional<std::uint32_t>, 2> emission_images, curve_images;
        /// @brief 仅自身 PS 真正声明和读取 R94/R95 时存在，不给 5efa 补白遮罩。
        std::optional<std::uint32_t> mask_image, disturbance_image;
    };
    /** @brief 各独立单层预乘程序的原位输入；不包含帧时钟或运行期覆盖行。 */
    struct NativeSinglePremultipliedInputs {
        /// @brief 分别保留 resource36 控制、resource16 时间 UV 和 resource12 字节染色四字。
        std::array<std::uint32_t, 4> controls, uv_control, tint_words;
    };
    /** @brief 按自身完整 PS/VS、technique、原始布局及启用消费者核对单层预乘来源。 */
    bool native_single_premultiplied_material(const MaterialSnapshot &);
    /** @brief 只在自身全部来源资格通过后发布 output，不授予预览上下文或运行期默认值。 */
    bool native_single_premultiplied_inputs(
        const MaterialSnapshot &, NativeSinglePremultipliedInputs &output, diagnostics::Failure &failure);
    /** @brief 独立 GA 程序的原始局部输入；不包含运行期材质表、姿态或帧默认值。 */
    struct NativeGaVariantInputs {
        /// @brief C16 作者时间 UV、C12 染色、C36 控制与 C8 光学字，保留 u32 原位。
        std::array<std::uint32_t, 4> uv_control, tint, controls, optical;
        /// @brief 仅自身 plain-Beer 程序实际读取的 R34 原图；不由 bit10 给其它 PS 推断。
        std::optional<std::uint32_t> absorption_image;
        /// @brief 本 PS 实际消费两指数背向散射；正面仍为自身单 DV。
        bool scatter;
        /// @brief 自身 PS 是否实际消费 SV_IsFrontFace 选择法线列符号。
        bool face_oriented;
        /// @brief 仅本 PS 自己有额外发光消费者时存在；不由其它 programme 的成功程度选择。
        std::optional<NativeGaExtraInputs> extra;
    };
    /// @brief 按各自完整 PS/VS、预通道、布局和启用字段读取；成功时才发布 output。
    bool native_ga_variant_inputs(
        const MaterialSnapshot &, NativeGaVariantInputs &output, diagnostics::Failure &failure);
    /** @brief 两个完整武器 PS 的 selector3 双组原字与原图；不承载 Source9 行或运行期选择器。 */
    struct NativeWeaponPairInputs {
        /// @brief R0/R3、R4/R7、R8/R11、R12/R15、R16/R19 的原始四字，按下组 / 上组顺序保留。
        std::array<std::array<std::uint32_t, 4>, 2> surfaces, coefficients, optical, tints, uv_controls;
        /// @brief 原 C36、C64 及仅 e7a 实际消费的 C37；未启用的方向输入不制造载荷。
        std::array<std::uint32_t, 4> controls, source_control, anisotropy{};
        /// @brief 下组颜色/法线/角度、上组法线/遮罩/吸收/角度、原权重与传感预载图像槽。
        std::array<std::uint32_t, 9> images{};
        std::optional<std::uint32_t> direction_image, screen_preload;
        /// @brief 由本 PS 自身原字决定的实际薄膜采样需求；资格和真实 LUT 可用性独立报告。
        bool film_sampling = false;
    };
    /// @brief 核对完整 PS/VS/预通道、精确局部分支、记录和图像声明，成功时才发布 output。
    bool native_weapon_pair_inputs(
        const MaterialSnapshot &, NativeWeaponPairInputs &output, diagnostics::Failure &failure);
    /// @brief 返回当前独立双组来源是否实际需要 source34；不推定原生 sampler 状态。
    bool native_weapon_pair_film_material(const MaterialSnapshot &);
    /** @brief 各自已核单表面光学程序的原字；不承载运行期选择器或原生帧默认值。 */
    struct NativeOpticalVariantInputs {
        /// @brief resource36、16、8、12 的完整四字；分别保留原控制、UV、光学和染色数据。
        std::array<std::uint32_t, 4> controls, uv_control, optical, tint;
        /// @brief 来源固定的 source16 屏幕位图需求；不是 shader 参数或可编辑的覆盖选择。
        bool screen_visibility_required = false;
    };
    /** @brief 两个独立光学发光 PS 的原位字段及第一活动发光层；不包含原生时钟或采样默认值。 */
    struct NativeOpticalEmissionInputs {
        NativeOpticalVariantInputs surface;
        /// @brief 按各自 packet 偏移保留 C108 控制、C110 染色和 C113 曲线完整四字。
        std::array<std::array<std::uint32_t, 4>, 3> extra_words;
        /// @brief 原 R34、R96、R99 在当前完整材质图像表中的槽；未启用层不创建图像来源。
        std::uint32_t absorption_image = 0, emission_image = 0, curve_image = 0;
    };
    /** @brief 按自身 PS/VS、布局、technique、图像和全部已接消费者核验，成功时才发布 output。 */
    bool native_optical_emission_inputs(
        const MaterialSnapshot &, NativeOpticalEmissionInputs &output, diagnostics::Failure &failure);
    /// @brief 返回自身来源是否符合已核光学发光分支，不授予模型请求或实时帧能力。
    bool native_optical_emission_material(const MaterialSnapshot &);
    /** @brief 原第二色层所消费的原始字与图像槽；UV 由当前几何提供。 */
    struct NativeOpticalColourLayer {
        std::array<std::uint32_t, 4> surface, coefficients, tint, uv;
        std::uint32_t colour_image;
        /// @brief 仅在当前原 C36 启用时保存 R50 图像槽。
        std::optional<std::uint32_t> weight_image;
    };
    /** @brief 自身不透明单 DV 或双方向光学输入；图像编号只引用当前完整材质来源表。 */
    struct NativeOpaqueOpticalInputs {
        NativeOpticalVariantInputs surface;
        /// @brief 自身原程序实际消费的 resource34 槽；已核关闭的吸收分支不声明该图。
        std::optional<std::uint32_t> absorption_image;
        /// @brief 仅自身双方向 PS 实际声明的 resource52 槽，不从相同编号推断用途。
        std::optional<std::uint32_t> anisotropy_image;
        /// @brief 原 C37 与 C38 完整字；调用方不以 host 预投影替代 shader 乘加。
        std::array<std::uint32_t, 4> anisotropy{}, lobe_colour{};
        /// @brief 只有原 C1 和 C36 选择了已核次级 UV 色层时才提供该输入。
        std::optional<NativeOpticalColourLayer> secondary_colour;
        /// @brief 由完整自身 PS 资格确定的输入种类，不是可编辑的原生运行期开关。
        bool anisotropic = false;
    };
    /// @brief 逐完整 shader、预通道、原字段和图像声明核验，成功后才发布 output。
    bool native_opaque_optical_inputs(
        const MaterialSnapshot &, NativeOpaqueOpticalInputs &output, diagnostics::Failure &failure);
    /// @brief 按完整 PS/VS、记录、实际启用图像与输出域核验本地光学程序。
    bool native_optical_variant_material(const MaterialSnapshot &);
    /// @brief 全部来源资格成功后才发布四组原字；时间和曝光由绑定阶段独立请求。
    bool native_optical_variant_inputs(
        const MaterialSnapshot &, NativeOpticalVariantInputs &output, diagnostics::Failure &failure);
    /** @brief 各自核验的高度散射 / Beer 层原字和实际吸收图像；不合并成预览系数。 */
    struct NativeHeightOpticalInputs {
        /// @brief resource8..11 原始四字，包含各层独立厚度和未截断吸收因子。
        std::array<std::array<std::uint32_t, 4>, 4> words;
        /// @brief 仅自身 Beer 程序且实际 bit10 启用时存在的 resource34..37 槽。
        std::array<std::optional<std::uint32_t>, 4> absorption_images;
        /// @brief 本程序自身是 Beer 响应还是两指数 SSS；不从文件名或图像内容推断。
        bool beer;
        /// @brief 是否真正消费原生 secondary UV/frame；现有主 UV 不能替代它。
        bool secondary_frame;
    };
    /// @brief 读取高度光学程序独立准入的原始依赖，不创建次级 UV、实例姿态或原生行。
    bool native_height_optical_inputs(
        const MaterialSnapshot &, NativeHeightOpticalInputs &output, diagnostics::Failure &failure);
    /** @brief 两个已核 distorted 变体的原字和额外贴图；存在性属于来源程序，不是游戏开关默认值。 */
    struct NativeDistortedPrimaryInputs {
        /// @brief resource36 的实际控制字，包括源 UV 选择与层遮罩位。
        std::array<std::uint32_t, 4> controls;
        /// @brief 仅 PS1c1ce 声明 resource108/110/113；PSdc608 不产生伪造原字。
        std::optional<std::array<std::array<std::uint32_t, 4>, 3>> extra_words;
        /// @brief PS1c1ce 的 resource96 RGBA 发光和 resource99 曲线原图槽。
        std::optional<std::uint32_t> extra_emission, extra_curve;
    };
    /// @brief 读取独立准入的 distorted 原始输入；不提供替代时钟、曝光、实例行或图像。
    bool native_distorted_primary_inputs(
        const MaterialSnapshot &, NativeDistortedPrimaryInputs &output, diagnostics::Failure &failure);
    /** @brief 读取已核主灯 profile 的原始 resource0 四个字，不将纯 UV 投影误作启用标记。
     * @param[out] operation_output 成功时接收 packet+36 的原始 u32；保留启用位和原生 UV 字。
     * @return 实际 PS/VS、记录与 resource0 声明均有效时返回 true。
     */
    bool native_primary_surface_words(const MaterialSnapshot &,
        std::array<std::uint32_t, 4> &operation_output,
        diagnostics::Failure &operation_failure);
    /** @brief 读取独立 c445 主灯核实际启用的 resource34 吸收图像槽。
     * @param[out] operation_output 成功时接收 packet+656 的真实槽；不属于本核或未启用 bit10 时为空。
     * @note 37 个纹理布局的 resource38 为 packet+672，不能由相邻 resource34 偏移代用。
     */
    bool native_primary_absorption_image(const MaterialSnapshot &,
        std::optional<std::uint32_t> &operation_output,
        diagnostics::Failure &operation_failure);
    /** @brief 读取已核主灯 profile 的 resource8 原始四字系数，分别保留厚度和吸收的原半精度位。
     * @param[out] operation_output 成功时接收 packet+164 原始 u32；字节平方、log2 与 half 因子保持原顺序。
     * @return 实际来源记录与 resource8 声明有效时返回 true。
     */
    bool native_primary_absorption_words(const MaterialSnapshot &,
        std::array<std::uint32_t, 4> &operation_output,
        diagnostics::Failure &operation_failure);
    /** @brief 读取已核本地主灯散射使用的 resource36 原始四个控制字。
     * @param[out] operation_output 成功时接收 packet+484 的原始 u32；不替换帧或动态姿态输入。
     * @return 声明、记录和源字段读取均有效时返回 true。
     */
    bool native_primary_scatter_controls(const MaterialSnapshot &,
        std::array<std::uint32_t, 4> &operation_output,
        diagnostics::Failure &operation_failure);
    /// @brief 核对本格式原生程序和记录准入，独立于实例、图像与 GPU 准备。
    bool material_program_admission(const MaterialSnapshot &fields,
        bool shader_identities,
        MaterialAdmission &operation_output,
        diagnostics::Failure &operation_failure);
} // namespace qcodex::asset_readers::ff24::native
