// Provider-owned IW FF24 material rules.
constexpr std::string_view r_RULE = "ff24.ps077a-basic";
constexpr std::string_view r_TRANSMISSION_RULE = "ff24.ps47df-transmission";
constexpr std::string_view r_LAYERED_TRANSMISSION_RULE = "ff24.psbd76-transmission";
constexpr std::string_view r_PREMULTIPLIED_RULE = "ff24.ps309c-premultiplied";
constexpr std::string_view r_PS = "077a9fe0331ed3489f3e786e3a899ad29e04c20760a1f7fd1ab51c6df84019f0";
constexpr std::string_view r_PS37 = "46ea7be2862eb63da92c4b3f009c4eaaccb2b1187b1ea949e2429e87bccd37f6";
constexpr std::string_view r_PS35 = "3e4a098d0b0c5d6694e5488087e1a6f6357e44e0704cd5e2c8b5396aca3a8742";
constexpr std::string_view r_VS35 = "e2fb569e9005283eade1d26035985147caacc29e939bfdde88581d68c465796a";
constexpr std::string_view r_PS_SH = "f854ee90d8df8e40f63c43710484b63c1f39018ef167ab5b6a487948c697c613";
constexpr std::string_view r_PS37_SH = "36781736eef51ebd60f1ab62ce2ec81a34b28b926b99b3e6384863415fcff228";
constexpr std::string_view r_PS_SH5E = "5e59990f7303720c2c538c4efb4ef47827ed7aa6969b3bacb90be04e5d7c650c";
constexpr std::string_view r_VS_SH5E = "40465e48f6c0475cfe94e1ce128e9cd90fd1bdcc2aadbefdc213549c5820b167";
constexpr std::string_view r_PS_SH34 = "d2dfc87ba5d0cea32cc7ddd001542492d596500aeb2091a126d323ac39498a26";
constexpr std::string_view r_VS_SH34 = "bc92a9c0301b7068ce5382041db7298d3e14024deea07a44df20aef19bd9cf9e";
constexpr std::string_view r_PS_SH_F9 = "f9b2116c79aee82b65209e339e4b76573e7753684d5130874a064c444a1b911a";
constexpr std::string_view r_VS_SH_F9 = "5a306607899f3aacb9ecc41294b5b91fc8a7094a00d3ec282c1f835b10eb736e";
constexpr std::string_view r_PS_PROP = "8785dc06a4d2a87f0d1a2e6b7ba821f6024d53fa16f3e8c2c630a7d636c366ea";
constexpr std::string_view r_PS_WEAPON = "1b7257172c1f16cc65f8d692ce3deb4e6d742fa7651b732a300dd2409681b22e";
/// @brief PS2649 的原生单层局部颜色程序，使用自身来源与原深度通道。
constexpr std::string_view r_PS_WEAPON_2649 = "264911724c18933a93f96a70dfa7948090b2e7611820dcfa2b59a5b4788d25fd";
constexpr std::string_view r_PS_EXTRA = "c445ac5295341bb2730773d7faff72bcf0e8f805aeabcb63af8158d8bdf005b6";
constexpr std::string_view r_PS_PROP_BASE = "9bf47d527418dc21070667b684d636b00571a603ae90cdabead25eecf0b474a0";
constexpr std::string_view r_PS_MULTICHANNEL = "6461f77b6c680d13f06e62f1dc56a218d90080fe0be7d6dd34d8d1e550f132a3";
/// @brief D1F6 的独立原生色程序，活动 normal8 层和双光滑度主灯另行核验。
constexpr std::string_view r_PS_D1F6 = "d1f6feb44a5b2ce5489ef3c4df40d7838f8c4e5f16845dbe0cbf983ea689f9f4";
/// @brief 原 3F8C 色程序，活动 normal4 层和局部主灯另行核验。
constexpr std::string_view r_PS_3F8C = "3f8cdb8231fbdd27dba73fac247f6fee8183c5087a2dee6cf3dd7e71e66ccf17";
/// @brief 独立核验的静态高度层人物 PS；参考实例标量由显式请求另行提供。
constexpr std::string_view r_PS_HEIGHT_REFERENCE = "9f7c75c8e4e08f7957035d3fd4850ab0e1f89ca44b2405d1b9412463a1428dc2";
/// @brief 自身视角高度层、normal4、活动 UV 与附加漫反射均已独立核验的 PS。
constexpr std::string_view r_PS_HEIGHT_VIEW = "3ceb48634b1c6a8cff4eb7594afe79f5a091ebcfcf18bf5d5ada7e0d09ba4b72";
constexpr std::string_view r_PS_DISTORTED = "57138b325be00f2fb09846a9179d9213e414805931f25335d61e85d857a600f6";
constexpr std::string_view r_PS_DISTORTED_SH = "dc6081b56061d3ed0900793f4fc10f5c8dffaac93215d8ef6ddb780f8765aaad";
constexpr std::string_view r_PS_DISTORTED_EXTRA = "1c1ce1f3fab5f0293f73e6ed46d0d70b4ce9b0a9229d113d5b2d7bbbcdad3dbb";
constexpr std::string_view r_PS_TRANSMISSION = "47df92f6a00fba4156dc9649d9c2368503f3cb1d83d50fc16126154691f2ba6f";
/// @brief 已在实际人物来源独立核验的薄层透射 PS；不由 VS 或常量数量推断身份。
constexpr std::string_view r_PS_TRANSMISSION_C964 = "c9644136f8d6e2dc7f599c015c8c5419bcb50055df077e4839670886d0c32bff";
constexpr std::string_view r_VS_TRANSMISSION = "093c95058783aa13dc2f7c7d77242627a8490bd2f230f968aab5a98480769331";
constexpr std::string_view r_PS_LAYERED_TRANSMISSION =
    "bd76a9f6110c1aeedc2a02f15095056f26e2cad47c71bae5e392f3f215af215c";
// 原生 SH 双面透射：kind24、32/37 行、resource38.a 厚度；完整 VS 仍使用已证 53e725。
constexpr std::string_view r_PS_SH_TRANSMISSION = "a796eb9e9fa3c0efe922ef25263f7992d065534ae76203b42ee1d8974c260edf";
constexpr std::string_view r_SH_TRANSMISSION_RULE = "ff24.psa796-sh-transmission";
constexpr std::string_view r_VS_LAYERED_TRANSMISSION =
    "53e7253042a4cc8373a5c0fa91e59d38edcfe9881dfbd569ad719e415590666f";
/// @brief 已恢复局部 atlas 运算但仍需原生每绘制四通道输入的颜色程序。
constexpr std::string_view r_PS_CHANNEL_ATLAS = "d11b712e5efc524a13afe4b5498c9a9c2d34ca484fefbf374a53bc606a536e5f";
constexpr std::string_view r_VS_CHANNEL_ATLAS = "d3a2a1bfd161e15bd9c62202ba0b7ed55067fec39b2a7852137a35d9568ac598";
constexpr std::string_view r_CHANNEL_ATLAS_RULE = "ff24.psd11b-channel-atlas";
/// @brief 直接采样 codeImages[152] 运行期 RTT 的颜色程序；该图像不在材质图像表中。
constexpr std::string_view r_PS_WATCH_RTT = "365ae2f810c9c7d90b844077f1c9ab952ab530b28bdfd558d8e943027a87d2e8";
constexpr std::string_view r_VS_WATCH_RTT = "8d7a78cf75fe088e791cace002e8c75e5e8399b249646f6bb0c1add42cfddfc5";
constexpr std::string_view r_WATCH_RTT_RULE = "ff24.ps365a-watch-rtt";
constexpr std::string_view r_PS_PREMULTIPLIED = "309c2fc2582eac2743b0ba115b4dfa81cfbb1ace936d2f8277ca51f31d8b0195";
constexpr std::string_view r_VS_PREMULTIPLIED = "127887b658c1ef0d8ad609bc4ab157460c4548c2b61a136362fcea924f5d6541";
/// @brief 已按自身单 DV、顶点 alpha 与预乘输出消费者核验的独立程序对。
constexpr std::string_view r_PS_PREMULTIPLIED_BASIC =
    "d4fab7b908186e10a3164059b72f208e1854a56b75a49be7b85e01567fe292c9";
constexpr std::string_view r_VS_PREMULTIPLIED_BASIC =
    "1a4ce2bbfd70c231c89873201e955ad0d22c1328dd6200eca55bd4c041906d25";
constexpr std::string_view r_PREPASS = "17dfc6dca0d4c6e501f6ef02c5d4b227e3cb99a27287a2af77e30bafa4d446b9";
constexpr std::string_view r_PREPASS_SH = "383b022e947d0b13e2412bf0a6faef126bd87b73f33e4aa8cc4a8900253b143b";
constexpr std::string_view r_PREPASS_SH_TRIANGLES = "26502c5f499079b6de4b483a7ff241fd22ac23b0821061716c84e4ad2fc3bc2e";
constexpr std::string_view r_PREPASS_SH_TRIANGLES_VS =
    "c804c541f5e4e970f0e9e8244a2ed41e0d7baa29ac46b3250745f4677fd4b018";
constexpr std::string_view r_PREPASS_REFERENCE_VS = "28e7a43315c457ab6399a4a302c34fa29a2f4e7f15e15bc143095a9f32f447ba";
constexpr std::string_view r_PREPASS_PIPELINE_TRIANGLES =
    "f8b55c7ade254427c85c6a582b101e109ec79ef5ff10b3b991cdfd5e64dba6b6";
constexpr std::string_view r_PREPASS_PIPELINE_PACKED =
    "c9593a0630bff2ba7346a8bfb0415d37d862820b6192cde10ff4e00ac2e38728";
constexpr std::string_view r_PREPASS_MASK37 = "7f11b5692917264901168ff54e4781c8beeea0104aad6ab609ebcff32cff3224";
constexpr std::string_view r_PREPASS_MASK37_VS = "7beb3d530ac409f391f638795d79e60d340a9c57f94fc8216ec685a0046b2c26";
constexpr std::string_view r_PREPASS_PROP = "7d2058e0ca093400b2afcc3d8b676395b3c46882733ab79117c4631823f474a0";
constexpr std::string_view r_PREPASS_MASK32 = "aa7c73c5cd3a8a0ca9fa98491b0b1f3f2ab527ea499b0709662b6149a36b8f24";
constexpr std::string_view r_PREPASS_MASK32_VS = "8a96b7cc349bb62c95d2c99cc4936689c7ef097299c72bb2684859b4b1395b37";
constexpr std::string_view r_PREPASS_MASK34 = "d6f5de19bb1de50b175d32df50630ec71acc6968ea955f5abc6652667e55411d";
constexpr std::string_view eye_PS = "2244163d44c1a50dfac014dba852dbed2fbc914870f54a18df1be7de341276b5";
constexpr std::string_view eye_PS_COMPACT = "8dd78a440dd769189e766c6d756bc1afdfb3221d599ab66a28b1bb7e0be08f05";
/** @brief 自身四曲线和第三层 mode0/8 的武器 PS；实例与来源请求另行核验。 */
constexpr std::string_view r_PS_WEAPON_HEIGHT = "82fcdda0e769faa7531b80e08b57a0ab3b11052bf0513976226dfe9c29d92376";
/** @brief D280 普通遮罩双方向表面，自身没有吸收图消费。 */
constexpr std::string_view r_PS_MASKED_ANISOTROPIC = "d28065d00a6b3f5b2c50b39df9718dccafe5943df4ab8f56a0b4049adbad9bfb";
/// @brief 与 D280 数值体相同的 1F35 原色程序，保留自己的七个纹理地址。
constexpr std::string_view r_PS_MASKED_ANISOTROPIC_1F35 =
    "1f355146b4770bbba6af51b1bac57628243ee2e4c08198a30283f072bddda3e8";
constexpr SurfaceProgram surfaces[] = {
    // 46ea local-material prefix with 35 constant rows: all 31 texture-tail addresses relocate by -32B.
    // Native lighting tail differs; this admits only the existing approximate local surface contract.
    {r_PS35, 35, 33, false},
    {"0251422b830fa83a469dc356feb13ee9c10e59bb6c713e201162fc7b4549b090", 34, 38, true},
    {r_PS_MASKED_ANISOTROPIC, 34, 34, true},
    {r_PS_MASKED_ANISOTROPIC_1F35, 34, 38, true},
    {"076cfc8ee3798eb49aa20413f684b2067f53ced11fbe03da02edd263c5601bdf", 46, 41, false},
    {"2439cff9c1e5c19feb41535b5b4d5d9e267b7c7a6d75af35cd48d1dd690d4d7c", 37, 34, false},
    {"305e6806cf9382a14760503e441d9c4245057bea23982ca8a0211e86c63f343b", 32, 33, false},
    {"3ceb48634b1c6a8cff4eb7594afe79f5a091ebcfcf18bf5d5ada7e0d09ba4b72", 32, 34, false},
    {"55b2e884c163a06ba5cfec5c2c596f73ebfb6d13150ecaeeb620b1c896772b2d", 32, 34, true},
    {"57dca8d6765e75ec4bb4f61ed80ec49460022234236d5febd8a58d49c02563ae", 46, 41, true},
    {"5efa489a87985c6a19b313117894f117f4c04f62a4943d4529015da1cf53fc62", 45, 39, false},
    {"652a6153631f25f3ad7fbde092480b0e3c7108c22710435d87f8360fec236311", 30, 33, true},
    {"68dd1947c530aec4b6f667fdcfc3603dbffde504c8a74b0ac405201f827286bb", 30, 33, true},
    {"729d537bc1f0262c4a670d87c06bb3bb9c4f536f658c1befd01682976fa09248", 32, 33, true},
    {"75ede9f02a749e890a9bc11ebfb73ac47c567f4962d413142fdf824efba1e9ef", 30, 37, true},
    {"7b06eb822b25ff97a6944d79d1dd8f53dc983d88dc3f1243ec097a2451b75741", 30, 33, false},
    {"7fa61eb07ace96ea180789afdfd7191177bfa0c63f0028db4032d0cc22a65268", 32, 38, true},
    {"82719849ee9b84392309d3faea334931f2b1508264c3057e07526de197f7fb74", 46, 40, false},
    {"93d54ad36c55cebf3d18121fff0affe39b81c82b386a60f9b2f0fb6577774f88", 32, 33, false},
    {"946e206e0108839b113c5945deeb7bb96ad6d3836d54c73951f7cf4479d15302", 32, 33, false},
    {"94f6876f4aa8eaf3082d86e8c9a734d506046960d28bc1763aac8f08dccdd447", 32, 33, true},
    {"99e24f2ea173bd25d4bcd35c41bacf0775552991855b91877e7eb57afd752465", 37, 34, false},
    {r_PS_HEIGHT_REFERENCE, 32, 34, false},
    {r_PS_WEAPON_HEIGHT, 30, 34, false},
    {"ae18f871bc564a89b11b86bc9d62e562d1ff66302b08094e70325dcaf30cb837", 32, 38, true},
    {"bf4eb4378ce3e740ebd777a0117fcb3cbd34dee5ac96e74cfcb6eef52370b7b1", 30, 34, true},
    {"c52d66e993e13cfe7d2607ebc520c875b9534bb42bd82ab4ef925c863c324755", 45, 40, false},
    {"c64f6f3e5e3d261062d01e1123e3c311ac5865f2afb0164c8834414544e236a9", 32, 38, true},
    {"cecadb1b89ae8089131195514cb332311bc10f4208caaffecf1763b091c53455", 45, 40, true},
    {"d307f9f427939afa9e646c3df92fd3bfef1dfe387128554c1b8a4a922c08f3ba", 30, 37, true},
    {"d88621e286059986a03005e229e17937c6b0b6c7c4bf1942c8b23ec54a4aa96e", 33, 34, false},
    {"dd8e2cbee0770c3470aaaa40e7cd716bdae3f49bd3ab53a0cfa97eb6f3baa729", 35, 33, true},
    {"e4e8d81be7ef32fe49d39140081f5ea1341774b5019c1e3a14ca1c1b4a641c2e", 37, 37, true},
    {"ebe2573915fb5ba9eefe28f703edb69099d411cc39384c486136db8da9c8bd77", 37, 37, false},
    {"ed8808bad00f29f94110bf019901358e132af5eba258cb137ea7767a3d0c2897", 32, 34, true},
    {"f65c0f130e51594e536c9b42f5e0365fc9cbb4dd711fa28163a6e1f9aaca9217", 30, 37, false},
};
constexpr std::pair<std::string_view, std::size_t> masked_profiles[] = {
    {"0043f62a63707314eedf4ebbdd430c0b7c7929417c6de5f7b7156f195565c2c7", 32},
    {"75df0a464f24598786fc144bc8c5425fdee16349a8858033b9782dbf219364ee", 46},
    {"0d841dbee190ae754f07c750b7f43abff058aa6a8f9e11600fcf72300c0fbdb4", 32},
    {"3b60b9a16a023b982a7a909a861961f9c2ba0e9d5a769fa17a54193458aaffbe", 46},
    {"4cd940d686fd8e3d7dd2070a37c198ba1c261f43ebd6c8d50f02dd61741e971a", 30},
    {"4c05dd60b25a71d05002dccaa2132972a6139510ebd11d0d33fbd562ea7ac18d", 34},
};
constexpr std::string_view height_profiles[] = {
    "d52dd58a375974124c90749c02c6944f2647932906779e6f1b6448e63d5968a0",
    "0b972b3fd0639ad31f5b49e7ab13aea4bc40ed1c08f7860b2217dca82bcef00f",
    "3332c4aa43ec13290e9c7f0be99fb72f1eabcbd39f3271a73b96273ba58d0de0",
    "e3332aea295574e7c3dcba592ca1924bcc8abec26acd64c2c1d7a5c5ea9cdd77",
};
constexpr std::pair<std::string_view, std::size_t> layer_masks[] = {
    {r_PS35, 124},
    {"57dca8d6765e75ec4bb4f61ed80ec49460022234236d5febd8a58d49c02563ae", 124},
    {"5efa489a87985c6a19b313117894f117f4c04f62a4943d4529015da1cf53fc62", 124},
    {"6461f77b6c680d13f06e62f1dc56a218d90080fe0be7d6dd34d8d1e550f132a3", 140},
    {"82719849ee9b84392309d3faea334931f2b1508264c3057e07526de197f7fb74", 124},
    {"93d54ad36c55cebf3d18121fff0affe39b81c82b386a60f9b2f0fb6577774f88", 124},
    {"cecadb1b89ae8089131195514cb332311bc10f4208caaffecf1763b091c53455", 124},
    {"d88621e286059986a03005e229e17937c6b0b6c7c4bf1942c8b23ec54a4aa96e", 124},
    {"dd8e2cbee0770c3470aaaa40e7cd716bdae3f49bd3ab53a0cfa97eb6f3baa729", 124},
    {"ebe2573915fb5ba9eefe28f703edb69099d411cc39384c486136db8da9c8bd77", 140},
    {"f65c0f130e51594e536c9b42f5e0365fc9cbb4dd711fa28163a6e1f9aaca9217", 140},
    {"d307f9f427939afa9e646c3df92fd3bfef1dfe387128554c1b8a4a922c08f3ba", 140},
};
constexpr std::string_view eye_VS = "756217a5ff64969ef1e9476703cadfce92bbb91b72c029be3dd913208134acb8";
constexpr std::string_view eye_VS_COMPACT = "03e5192acbe7d8c1311a9a5c2d0a67d88bf4e8a3e33f49bdcd9a70ee4be43497";
constexpr std::string_view eye_PREPASS_PS = "17dfc6dca0d4c6e501f6ef02c5d4b227e3cb99a27287a2af77e30bafa4d446b9";
constexpr std::string_view eye_PREPASS_VS = "c804c541f5e4e970f0e9e8244a2ed41e0d7baa29ac46b3250745f4677fd4b018";
constexpr std::string_view r_PS_PREMULTIPLIED_A923 =
    "a923b258fda5934b25a2b131d89fd0f1ec22f94abb6a4a901f72e024a65fc69e";
constexpr std::string_view r_PS_PREMULTIPLIED_28A3 =
    "28a3cb3db4463e657970ce1b42a401ab199d7bcd0a6b092c01a7cfe04d95e367";
/// @brief PS71EC 使用原始顶点覆盖率，已核的文件分支关闭 R12。
constexpr std::string_view r_PS_PREMULTIPLIED_71EC =
    "71ecae17b77a1b52c30158b78754c00a928697e2f1b3b39b6ffdc74085a29acc";
/// @brief PS0246 的普通输出在三个目的损失通道写入同一顶点覆盖率平方。
constexpr std::string_view r_PS_DUAL_SOURCE_0246 =
    "02466f3a7128a2ba6d3af3bcc28bd3aea95b4b235ca120a224093c5bd6b7ca68";
constexpr std::string_view r_PS_OPTICAL_69E8 =
    "69e84c03ad6d63e487c8494f0e4b832279dbb43070962b9f0dae2dbb3199f497";
constexpr std::string_view r_PS_OPTICAL_7F2F =
    "7f2f3a563b7624c0ad51bca1c704977280f65d28d7702bbd4cce6a4aa82a7c37";
/// @brief PS6D2F 将固定的 Alpha 1 写入单一颜色目标，按自身预乘状态计算目的损失。
constexpr std::string_view r_PS_OPTICAL_6D2F =
    "6d2fe4c060a5979a03e17ffe282f0c9114d7ea2c20991c4e713b2716b5066a8d";
/// @brief PSAD4B 的双面液体响应按原覆盖率的两次乘法生成标量 Alpha。
constexpr std::string_view r_PS_OPTICAL_AD4B =
    "ad4b7fdbefd868741803a865fb292efec4fd55701e463dca9cea394d3d7f54d7";
/// @brief PS7615 保留原顶点覆盖和标量目的损失，使用自身单面程序及材质图像。
constexpr std::string_view r_PS_OPTICAL_7615 =
    "7615cdb5e0c89c3d1d0460e4f0dbd3cfddf0c7c197dffcd75ebbaac7b295b4ce";
/// @brief PS8AFF 先平方原顶点覆盖率，再乘逐通道的原目的损失。
constexpr std::string_view r_PS_OPTICAL_8AFF =
    "8aff8a6dd2848c8f36c466994a893707cbe581310a83cde2426b48badeca1797";
constexpr TransparentProgram transparent_profiles[] = {
    {r_PS_OPTICAL_8AFF,
        "f6af27e7321d12b7b125a9302dab746c38c11377579c3d4cef9ef48d43945e3f",
        30,
        37,
        false,
        false},
    {r_PS_DUAL_SOURCE_0246,
        "f6af27e7321d12b7b125a9302dab746c38c11377579c3d4cef9ef48d43945e3f",
        30,
        33,
        false,
        false},
    {r_PS_PREMULTIPLIED_71EC,
        "f6af27e7321d12b7b125a9302dab746c38c11377579c3d4cef9ef48d43945e3f",
        30,
        33,
        false,
        true},
    {r_PS_OPTICAL_7615,
        "72e8f66cf1c74d7a6df8a9627ae72082aae32536be72f6d2a457b795f56dc066",
        30,
        37,
        false,
        true},
    {r_PS_OPTICAL_AD4B,
        "72e8f66cf1c74d7a6df8a9627ae72082aae32536be72f6d2a457b795f56dc066",
        30,
        37,
        true,
        true},
    {r_PS_OPTICAL_6D2F,
        "ce2dd07c46e8d5e79814d7d2c01fe8e841a75677e9ff54876c0a87486ec5e230",
        30,
        37,
        false,
        true},
    {r_PS_OPTICAL_7F2F,
        "f6af27e7321d12b7b125a9302dab746c38c11377579c3d4cef9ef48d43945e3f",
        30,
        37,
        false,
        true},
    {"77c3707a2d339e9df455a6fe7335f1e09f4729bdbe9c35db22918b7651135eb9",
        "b0b14be204120ab079e00301dc59fe1e06c73c42a864439ec939d413d71d28ec",
        32,
        37,
        false,
        true},
    {"5381818b80e172cba7a910b68b41ea986984eed26b709907487740a5f46cc283",
        "92e15c7ba1ff23e775a7adb0061799a55d2d8cec3dc0ee1e353ea9ec857df7d0",
        34,
        34,
        false,
        false},
    {"dafc561c63e977ec44d695e75535c7b4d93474b624531321c1c7318b5766e0c2",
        "1a8877b90dfcd84f3ce1bf0e533a3b32e0c46d3977bf04fd905e46ebe5ba1325",
        30,
        38,
        false,
        false},
    {"55e8da1994ac99bfe3db1ce48915b189a19e8eb4eeb1a0135055ad3895d6ea61",
        "1a8877b90dfcd84f3ce1bf0e533a3b32e0c46d3977bf04fd905e46ebe5ba1325",
        30,
        37,
        false,
        false},
    {"b668c2dfc94abd4f5d0c508c22a787d57b4010f9eb138f5ff3657d7f9e25c49c",
        "1a8877b90dfcd84f3ce1bf0e533a3b32e0c46d3977bf04fd905e46ebe5ba1325",
        32,
        38,
        false,
        false},
    {"b26bea9a002f2d65bf94b4c8a11029fe91e4514fa44a93e99deb92821d289672",
        "1a8877b90dfcd84f3ce1bf0e533a3b32e0c46d3977bf04fd905e46ebe5ba1325",
        32,
        38,
        false,
        false},
    {"a3139bfbbf82ba1e0069edb1db1d03a262b36cfccfe46b61d53cc548f59e30a2",
        "2a3812941f96761edb1e9c7e6ff37d973f4049ac6962f47aa08f59852a9a57a9",
        32,
        37,
        false,
        false},
    {"3935ec360baff8622f54442186a6109ca94a2c9a3be8a2ea41d022b41d07d814",
        "57cd4eaedd04d6ecde9da8dd259b6922cf5fa3ac695423db6346c9ac0eca39df",
        32,
        37,
        false,
        false},
    {"529109172dde197b0c074ee855cf9fe9489ca5dc4e39d2728c5848ab769a15a4",
        "b941a2a4292e4548fb7bfadcab4400796c3d5257125c630fd10d5f2d63205e17",
        32,
        37,
        false,
        false},
    {"da21e439e6824aacf66e292ab3534ad32077ff9409072309db03992e76661b23",
        "82e4943e5f67009fcee583e3f86aca58883a6d292a171db739447be49469bf86",
        32,
        37,
        false,
        false},
    {"ef2a988017d76056676b8fa84b407468f96187443cb4d05793c02f20fdd9b156",
        "72e8f66cf1c74d7a6df8a9627ae72082aae32536be72f6d2a457b795f56dc066",
        30,
        37,
        false,
        true},
    {"211dda00340cc191298377d3ed2c069d9ffb7053b53d8f662b1a6361fdc1709c",
        "093c95058783aa13dc2f7c7d77242627a8490bd2f230f968aab5a98480769331",
        32,
        37,
        false,
        false},
    {"d4fab7b908186e10a3164059b72f208e1854a56b75a49be7b85e01567fe292c9",
        "1a4ce2bbfd70c231c89873201e955ad0d22c1328dd6200eca55bd4c041906d25",
        32,
        33,
        false,
        true},
    {"de9043c1bf469bae2dc29aa86c657e770622a9cd53280a508f7ef68d3bc8a380",
        "1a4ce2bbfd70c231c89873201e955ad0d22c1328dd6200eca55bd4c041906d25",
        45,
        43,
        false,
        true},
    {"c39428beb5c18b9d27a0dd51a42bcb21730a900cd55a638349c1b62287207747",
        "74f19ebbb45a0eec52e8c5f5d96424067fc024f02be0e4136a0a34e7c83337d2",
        43,
        43,
        false,
        true},
    {"f0b85af189583ee3119690218d9fad5b10548967b780c2f0b108aacc7b3c2799",
        "127887b658c1ef0d8ad609bc4ab157460c4548c2b61a136362fcea924f5d6541",
        32,
        33,
        true,
        true},
    {r_PS_PREMULTIPLIED_A923,
        "127887b658c1ef0d8ad609bc4ab157460c4548c2b61a136362fcea924f5d6541",
        32,
        33,
        true,
        true},
    {"0400409c6010b58d4df554aa135dc850b1d13b5f5fadb5273cb49d7440c9902b",
        "127887b658c1ef0d8ad609bc4ab157460c4548c2b61a136362fcea924f5d6541",
        32,
        37,
        true,
        true},
    {r_PS_OPTICAL_69E8,
        "127887b658c1ef0d8ad609bc4ab157460c4548c2b61a136362fcea924f5d6541",
        32,
        37,
        true,
        true},
    {r_PS_TRANSMISSION_C964, "53e7253042a4cc8373a5c0fa91e59d38edcfe9881dfbd569ad719e415590666f", 32, 37, false, false},
    {"08552dc36516625d51d039361a0ad7acd5f0415fa5797bf10371bb9ea8ea7c2c",
        "53e7253042a4cc8373a5c0fa91e59d38edcfe9881dfbd569ad719e415590666f",
        32,
        37,
        false,
        true},
    {"5192fa15ae74a1f0a6db7e9d695425540a369809d52caa08123a02a2a303e86d",
        "53e7253042a4cc8373a5c0fa91e59d38edcfe9881dfbd569ad719e415590666f",
        32,
        37,
        false,
        false},
    {"8ee041d34e88050e7f3e67d20dd62d1e8c53a9eaede720e432a3b5c7a693b778",
        "53e7253042a4cc8373a5c0fa91e59d38edcfe9881dfbd569ad719e415590666f",
        32,
        37,
        false,
        true},
    {"c6299ad1356d88eff7cb9e6b6c326a80da7bdaaef595acda15c9aab60f3f215a",
        "5a306607899f3aacb9ecc41294b5b91fc8a7094a00d3ec282c1f835b10eb736e",
        32,
        37,
        false,
        false},
    {"105cabfee586c762d1f7046480e6916e1a9dc812ffa4a3eaf541519f001c4dc2",
        "5a306607899f3aacb9ecc41294b5b91fc8a7094a00d3ec282c1f835b10eb736e",
        32,
        37,
        false,
        false},
    {"d151f9d0b391b386ebcf48da6e33a4b82ef398246f7945ce64bf48352a10fd90",
        "72e8f66cf1c74d7a6df8a9627ae72082aae32536be72f6d2a457b795f56dc066",
        30,
        37,
        false,
        true},
    {"429cf5d000ac24b90aae54b81d252391abc3c5fe793fb0699e15d779b7fa7c4d",
        "1a4ce2bbfd70c231c89873201e955ad0d22c1328dd6200eca55bd4c041906d25",
        32,
        33,
        false,
        true},
    {"078f0a023143c805623b656edd092a5d30f70f1ee14480c33d483b1a7b333f50",
        "1a4ce2bbfd70c231c89873201e955ad0d22c1328dd6200eca55bd4c041906d25",
        32,
        37,
        false,
        true},
    {"678099e88dd19d9510178fd071892f225665edf71aa3de5ddcdfe5a241412674",
        "6ebf3a7638b846df2f4e478a8882a71cc1ca7c23fe2975eb25145e516f57b875",
        30,
        37,
        true,
        true},
    {"ddbdac1e76fe0e4842389e0b66072d5a4fc818c916e16274f7fc537d1f32a01d",
        "ce2dd07c46e8d5e79814d7d2c01fe8e841a75677e9ff54876c0a87486ec5e230",
        30,
        37,
        false,
        false},
    {"54288497c548bb6a64d790c640da452dd78c9fa9709255a2f754afbdf29f9569",
        "f6af27e7321d12b7b125a9302dab746c38c11377579c3d4cef9ef48d43945e3f",
        30,
        33,
        false,
        true},
    {r_PS_PREMULTIPLIED_28A3,
        "f6af27e7321d12b7b125a9302dab746c38c11377579c3d4cef9ef48d43945e3f",
        30,
        33,
        false,
        true},
    {"6f89103e9168ec95a022d93a349eead710b07b9affb911205dcaedc504015ab1",
        "127887b658c1ef0d8ad609bc4ab157460c4548c2b61a136362fcea924f5d6541",
        32,
        37,
        true,
        true},
    {"d1c77933ee96c429309a74d02ca859d40c7d3fb2863043a27ce9e987adb015c7",
        "53e7253042a4cc8373a5c0fa91e59d38edcfe9881dfbd569ad719e415590666f",
        32,
        37,
        false,
        false},
    {"2e9ef70dd7d50d72eadce79cd8431980c19a03a9e19eb6288b023602dc866004",
        "53e7253042a4cc8373a5c0fa91e59d38edcfe9881dfbd569ad719e415590666f",
        32,
        37,
        false,
        false},
};
