// Provider-owned IW FF24 material rules.
constexpr std::string_view r_RULE = "ff24.ps077a-basic";
constexpr std::string_view r_TRANSMISSION_RULE = "ff24.ps47df-transmission";
constexpr std::string_view r_LAYERED_TRANSMISSION_RULE = "ff24.psbd76-transmission";
constexpr std::string_view r_PREMULTIPLIED_RULE = "ff24.ps309c-premultiplied";
constexpr std::string_view r_PS = "28085b68a13d5ce0";
constexpr std::string_view r_PS37 = "1e3d64d561b68f2d";
constexpr std::string_view r_PS35 = "6eab4f5d3d22c66b";
constexpr std::string_view r_VS35 = "23c37fcbf93fb47e";
constexpr std::string_view r_PS_SH = "5c8b1675448a7883";
constexpr std::string_view r_PS37_SH = "039170a9d94e58ce";
constexpr std::string_view r_PS_SH5E = "5b98d609d18cfefc";
constexpr std::string_view r_VS_SH5E = "4b6924b942194f2a";
constexpr std::string_view r_PS_SH34 = "53e3320325879135";
constexpr std::string_view r_VS_SH34 = "772df81c0c60bc00";
constexpr std::string_view r_PS_SH_F9 = "3df8c7e6a81a5491";
constexpr std::string_view r_VS_SH_F9 = "0ed91ef3802562b8";
constexpr std::string_view r_PS_PROP = "2b874ec4f9db72c7";
constexpr std::string_view r_PS_WEAPON = "489fdca23a69d5e6";
/// @brief PS2649 的原生单层局部颜色程序，使用自身来源与原深度通道。
constexpr std::string_view r_PS_WEAPON_2649 = "7578de45cf87216c";
constexpr std::string_view r_PS_EXTRA = "17abbfe9ff0a9e00";
constexpr std::string_view r_PS_PROP_BASE = "75571d9a40f0b5af";
constexpr std::string_view r_PS_MULTICHANNEL = "46b52fdd3f11cd22";
/// @brief D1F6 的独立原生色程序，活动 normal8 层和双光滑度主灯另行核验。
constexpr std::string_view r_PS_D1F6 = "09aa5aaa4fe2e5e8";
/// @brief 原 3F8C 色程序，活动 normal4 层和局部主灯另行核验。
constexpr std::string_view r_PS_3F8C = "43bf5757494b257a";
/// @brief 独立核验的静态高度层人物 PS；参考实例标量由显式请求另行提供。
constexpr std::string_view r_PS_HEIGHT_REFERENCE = "300de449c825c2ae";
/// @brief 自身视角高度层、normal4、活动 UV 与附加漫反射均已独立核验的 PS。
constexpr std::string_view r_PS_HEIGHT_VIEW = "0000000000000000";
constexpr std::string_view r_PS_DISTORTED = "0000000000000000";
constexpr std::string_view r_PS_DISTORTED_SH = "0000000000000000";
constexpr std::string_view r_PS_DISTORTED_EXTRA = "0000000000000000";
constexpr std::string_view r_PS_TRANSMISSION = "216dd8b043fbf4bf";
/// @brief 已在实际人物来源独立核验的薄层透射 PS；不由 VS 或常量数量推断身份。
constexpr std::string_view r_PS_TRANSMISSION_C964 = "105b9974346ea980";
constexpr std::string_view r_VS_TRANSMISSION = "524efe97472fc4d2";
constexpr std::string_view r_PS_LAYERED_TRANSMISSION =
    "0000000000000000";
// 原生 SH 双面透射：kind24、32/37 行、resource38.a 厚度；完整 VS 仍使用已证 53e725。
constexpr std::string_view r_PS_SH_TRANSMISSION = "0000000000000000";
constexpr std::string_view r_SH_TRANSMISSION_RULE = "ff24.psa796-sh-transmission";
constexpr std::string_view r_VS_LAYERED_TRANSMISSION =
    "058bbdfbff38ad20";
/// @brief 已恢复局部 atlas 运算但仍需原生每绘制四通道输入的颜色程序。
constexpr std::string_view r_PS_CHANNEL_ATLAS = "44bc8a4be01bb78b";
constexpr std::string_view r_VS_CHANNEL_ATLAS = "521cef4f550f18c0";
constexpr std::string_view r_CHANNEL_ATLAS_RULE = "ff24.psd11b-channel-atlas";
/// @brief 直接采样 codeImages[152] 运行期 RTT 的颜色程序；该图像不在材质图像表中。
constexpr std::string_view r_PS_WATCH_RTT = "0000000000000000";
constexpr std::string_view r_VS_WATCH_RTT = "0000000000000000";
constexpr std::string_view r_WATCH_RTT_RULE = "ff24.ps365a-watch-rtt";
constexpr std::string_view r_PS_PREMULTIPLIED = "438c14a614164658";
constexpr std::string_view r_VS_PREMULTIPLIED = "6e4846681cdff28c";
/// @brief 已按自身单 DV、顶点 alpha 与预乘输出消费者核验的独立程序对。
constexpr std::string_view r_PS_PREMULTIPLIED_BASIC =
    "373988382bf73bb0";
constexpr std::string_view r_VS_PREMULTIPLIED_BASIC =
    "297dbb7c65fbe421";
constexpr std::string_view r_PREPASS = "6f30b47a7bfcc19b";
constexpr std::string_view r_PREPASS_SH = "337ac843308ccf29";
constexpr std::string_view r_PREPASS_SH_TRIANGLES = "0000000000000000";
constexpr std::string_view r_PREPASS_SH_TRIANGLES_VS =
    "4054d660ce2690b7";
constexpr std::string_view r_PREPASS_REFERENCE_VS = "1326a4c265892554";
constexpr std::string_view r_PREPASS_PIPELINE_TRIANGLES =
    "6387d0c03ab07676";
constexpr std::string_view r_PREPASS_PIPELINE_PACKED =
    "0aa893ffa5881027";
constexpr std::string_view r_PREPASS_MASK37 = "0000000000000000";
constexpr std::string_view r_PREPASS_MASK37_VS = "035a9c9ad72727cc";
constexpr std::string_view r_PREPASS_PROP = "7d42a120b1b2ec75";
constexpr std::string_view r_PREPASS_MASK32 = "6862ac6751af4785";
constexpr std::string_view r_PREPASS_MASK32_VS = "7b8c44bfd0ad0828";
constexpr std::string_view r_PREPASS_MASK34 = "3261d817c9983b49";
constexpr std::string_view eye_PS = "4745a1a331ec1507";
constexpr std::string_view eye_PS_COMPACT = "0000000000000000";
/** @brief 自身四曲线和第三层 mode0/8 的武器 PS；实例与来源请求另行核验。 */
constexpr std::string_view r_PS_WEAPON_HEIGHT = "20f657180cbfb286";
/** @brief D280 普通遮罩双方向表面，自身没有吸收图消费。 */
constexpr std::string_view r_PS_MASKED_ANISOTROPIC = "4566ad47bd566456";
/// @brief 与 D280 数值体相同的 1F35 原色程序，保留自己的七个纹理地址。
constexpr std::string_view r_PS_MASKED_ANISOTROPIC_1F35 =
    "1b9043b7438ad9fb";
constexpr SurfaceProgram surfaces[] = {
    // 46ea local-material prefix with 35 constant rows: all 31 texture-tail addresses relocate by -32B.
    // Native lighting tail differs; this admits only the existing approximate local surface contract.
    {r_PS35, 35, 33, false},
    {"517e0a394adbb761", 34, 38, true},
    {r_PS_MASKED_ANISOTROPIC, 34, 34, true},
    {r_PS_MASKED_ANISOTROPIC_1F35, 34, 38, true},
    {"0000000000000000", 46, 41, false},
    {"0000000000000000", 37, 34, false},
    {"59319e08b6913667", 32, 33, false},
    {"0000000000000000", 32, 34, false},
    {"55e562dc7214200e", 32, 34, true},
    {"0000000000000000", 46, 41, true},
    {"0000000000000000", 45, 39, false},
    {"6351b7fb8d8f15c2", 30, 33, true},
    {"2d411a8255359084", 30, 33, true},
    {"5044c5fdeb570629", 32, 33, true},
    {"6d8f892d50b93038", 30, 37, true},
    {"0000000000000000", 30, 33, false},
    {"22725506fb58a51f", 32, 38, true},
    {"0000000000000000", 46, 40, false},
    {"0000000000000000", 32, 33, false},
    {"21e827895004e950", 32, 33, false},
    {"0000000000000000", 32, 33, true},
    {"0000000000000000", 37, 34, false},
    {r_PS_HEIGHT_REFERENCE, 32, 34, false},
    {r_PS_WEAPON_HEIGHT, 30, 34, false},
    {"2998bad48f6ff9f6", 32, 38, true},
    {"0000000000000000", 30, 34, true},
    {"0000000000000000", 45, 40, false},
    {"79839325600a44e9", 32, 38, true},
    {"0000000000000000", 45, 40, true},
    {"0000000000000000", 30, 37, true},
    {"0000000000000000", 33, 34, false},
    {"4f3593d451d7c769", 35, 33, true},
    {"0000000000000000", 37, 37, true},
    {"0000000000000000", 37, 37, false},
    {"0000000000000000", 32, 34, true},
    {"0000000000000000", 30, 37, false},
};
constexpr std::pair<std::string_view, std::size_t> masked_profiles[] = {
    {"0000000000000000", 32},
    {"0000000000000000", 46},
    {"300201a0f8edb0ef", 32},
    {"0000000000000000", 46},
    {"447e062632aee949", 30},
    {"4ec3038b1b6b0c52", 34},
};
constexpr std::string_view height_profiles[] = {
    "30c1be315c74d054",
    "0000000000000000",
    "743196824c745543",
    "0ba1e1acff72b405",
};
constexpr std::pair<std::string_view, std::size_t> layer_masks[] = {
    {r_PS35, 124},
    {"0000000000000000", 124},
    {"0000000000000000", 124},
    {"46b52fdd3f11cd22", 140},
    {"0000000000000000", 124},
    {"0000000000000000", 124},
    {"0000000000000000", 124},
    {"0000000000000000", 124},
    {"4f3593d451d7c769", 124},
    {"0000000000000000", 140},
    {"0000000000000000", 140},
    {"0000000000000000", 140},
};
constexpr std::string_view eye_VS = "5d561614c171877d";
constexpr std::string_view eye_VS_COMPACT = "14299662318874bd";
constexpr std::string_view eye_PREPASS_PS = "6f30b47a7bfcc19b";
constexpr std::string_view eye_PREPASS_VS = "4054d660ce2690b7";
constexpr std::string_view r_PS_PREMULTIPLIED_A923 =
    "0206297fe23e7af0";
constexpr std::string_view r_PS_PREMULTIPLIED_28A3 =
    "0000000000000000";
/// @brief PS71EC 使用原始顶点覆盖率，已核的文件分支关闭 R12。
constexpr std::string_view r_PS_PREMULTIPLIED_71EC =
    "1e67335a21dfe6cd";
/// @brief PS0246 的普通输出在三个目的损失通道写入同一顶点覆盖率平方。
constexpr std::string_view r_PS_DUAL_SOURCE_0246 =
    "354fc38317580dca";
constexpr std::string_view r_PS_OPTICAL_69E8 =
    "4933753b85aed907";
constexpr std::string_view r_PS_OPTICAL_7F2F =
    "28923eb447fd76c0";
/// @brief PS6D2F 将固定的 Alpha 1 写入单一颜色目标，按自身预乘状态计算目的损失。
constexpr std::string_view r_PS_OPTICAL_6D2F =
    "6ccac8a0cac091e0";
/// @brief PSAD4B 的双面液体响应按原覆盖率的两次乘法生成标量 Alpha。
constexpr std::string_view r_PS_OPTICAL_AD4B =
    "3ad3bbd1d339006c";
/// @brief PS7615 保留原顶点覆盖和标量目的损失，使用自身单面程序及材质图像。
constexpr std::string_view r_PS_OPTICAL_7615 =
    "20b5938919116b00";
/// @brief PS8AFF 先平方原顶点覆盖率，再乘逐通道的原目的损失。
constexpr std::string_view r_PS_OPTICAL_8AFF =
    "5617a8ab3c24da48";
constexpr TransparentProgram transparent_profiles[] = {
    {r_PS_OPTICAL_8AFF,
        "1d73c83f4681d3a4",
        30,
        37,
        false,
        false},
    {r_PS_DUAL_SOURCE_0246,
        "1d73c83f4681d3a4",
        30,
        33,
        false,
        false},
    {r_PS_PREMULTIPLIED_71EC,
        "1d73c83f4681d3a4",
        30,
        33,
        false,
        true},
    {r_PS_OPTICAL_7615,
        "21dd2c6f59ea8e3a",
        30,
        37,
        false,
        true},
    {r_PS_OPTICAL_AD4B,
        "21dd2c6f59ea8e3a",
        30,
        37,
        true,
        true},
    {r_PS_OPTICAL_6D2F,
        "50817dca5fa0bb96",
        30,
        37,
        false,
        true},
    {r_PS_OPTICAL_7F2F,
        "1d73c83f4681d3a4",
        30,
        37,
        false,
        true},
    {"2731eebc50ca3a8d",
        "737b17dbab591ada",
        32,
        37,
        false,
        true},
    {"1b156f96525feeed",
        "6b77ff19f65e2459",
        34,
        34,
        false,
        false},
    {"0000000000000000",
        "47c851fa4b3066a3",
        30,
        38,
        false,
        false},
    {"2b4b8a0d972a8ddd",
        "47c851fa4b3066a3",
        30,
        37,
        false,
        false},
    {"0000000000000000",
        "47c851fa4b3066a3",
        32,
        38,
        false,
        false},
    {"0000000000000000",
        "47c851fa4b3066a3",
        32,
        38,
        false,
        false},
    {"5b69141596e2a410",
        "6fcd0c8967fa84e7",
        32,
        37,
        false,
        false},
    {"0000000000000000",
        "0000000000000000",
        32,
        37,
        false,
        false},
    {"45fad541daa8d61a",
        "6bd0cfedad254c2f",
        32,
        37,
        false,
        false},
    {"0650dfd237a799a7",
        "60552a5d10c5ba02",
        32,
        37,
        false,
        false},
    {"131338c0ffe46624",
        "21dd2c6f59ea8e3a",
        30,
        37,
        false,
        true},
    {"68591cbe546b2cdb",
        "524efe97472fc4d2",
        32,
        37,
        false,
        false},
    {"373988382bf73bb0",
        "297dbb7c65fbe421",
        32,
        33,
        false,
        true},
    {"0000000000000000",
        "297dbb7c65fbe421",
        45,
        43,
        false,
        true},
    {"0000000000000000",
        "0063412b806d60ee",
        43,
        43,
        false,
        true},
    {"0000000000000000",
        "6e4846681cdff28c",
        32,
        33,
        true,
        true},
    {r_PS_PREMULTIPLIED_A923,
        "6e4846681cdff28c",
        32,
        33,
        true,
        true},
    {"0000000000000000",
        "6e4846681cdff28c",
        32,
        37,
        true,
        true},
    {r_PS_OPTICAL_69E8,
        "6e4846681cdff28c",
        32,
        37,
        true,
        true},
    {r_PS_TRANSMISSION_C964, "058bbdfbff38ad20", 32, 37, false, false},
    {"0000000000000000",
        "058bbdfbff38ad20",
        32,
        37,
        false,
        true},
    {"0000000000000000",
        "058bbdfbff38ad20",
        32,
        37,
        false,
        false},
    {"0000000000000000",
        "058bbdfbff38ad20",
        32,
        37,
        false,
        true},
    {"0000000000000000",
        "0ed91ef3802562b8",
        32,
        37,
        false,
        false},
    {"0000000000000000",
        "0ed91ef3802562b8",
        32,
        37,
        false,
        false},
    {"0000000000000000",
        "21dd2c6f59ea8e3a",
        30,
        37,
        false,
        true},
    {"0000000000000000",
        "297dbb7c65fbe421",
        32,
        33,
        false,
        true},
    {"0000000000000000",
        "297dbb7c65fbe421",
        32,
        37,
        false,
        true},
    {"0000000000000000",
        "2a2fc009ecddcaad",
        30,
        37,
        true,
        true},
    {"0000000000000000",
        "50817dca5fa0bb96",
        30,
        37,
        false,
        false},
    {"0000000000000000",
        "1d73c83f4681d3a4",
        30,
        33,
        false,
        true},
    {r_PS_PREMULTIPLIED_28A3,
        "1d73c83f4681d3a4",
        30,
        33,
        false,
        true},
    {"0000000000000000",
        "6e4846681cdff28c",
        32,
        37,
        true,
        true},
    {"0000000000000000",
        "058bbdfbff38ad20",
        32,
        37,
        false,
        false},
    {"0000000000000000",
        "058bbdfbff38ad20",
        32,
        37,
        false,
        false},
};
