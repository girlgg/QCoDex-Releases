#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
namespace qcodex::asset_readers::ff24::native {
    namespace serialization {
        struct StructuredRecord;
    }
    // IW FF24 registry 0x90B0FD0 / 0x90B3EB0: provider-owned format facts.
    /// @brief 非零 presence 打开的原始数组。偏移、宽度、步长和对齐均以字节计。
    struct CountedPayload {
        std::size_t slot = 0, count_offset = 0, count_width = 0, stride = 0, alignment = 0;
        std::optional<std::uint32_t> stream;
        std::uint32_t extra_count = 0;
        bool signed_count = false;

        /// @brief 有额外元素时沿用原生的 u32 回绕计算。
        static std::uint64_t element_count(std::uint64_t count, std::uint32_t extra_count) {
            return extra_count ? static_cast<std::uint32_t>(count + extra_count) : count;
        }
    };

    /** @brief FF24 注册表声明的原生头大小、名称及原始键位置。 */
    struct Type {
        std::string_view name;
        /// @brief 固定原生头的字节数，不包含子结构及外部载荷。
        std::size_t size;
        /// @brief 名称字段及原始键字段在固定头内的字节偏移；不存在的字段为nullopt。
        std::optional<std::size_t> name_offset, key_offset;
        /// @brief 原生注册回调固定返回的键；不以显示名称替换该值。
        std::optional<std::uint64_t> fixed_key;
        /// @brief 开始读取原生子体时切换至的逻辑流。
        std::uint32_t child_stream = 15;
        /// @brief 仅用于已证实按一个 presence 数组读取子体的类型。
        std::optional<CountedPayload> payload;
        /// @brief 冻结在同一个来源配置中的有序子体和原始字段声明。
        const serialization::StructuredRecord *structured = nullptr;
        /// @brief 原生包装只消费固定根。由已核验的根配置显式声明。
        bool fixed_body = false;
    };
    /// @brief 稳定的原生类型标识及提供方原始字段能力。
    struct KindIdentity {
        std::string_view name;
        bool registered_key;
    };
    inline constexpr std::array<KindIdentity, 250> asset_types = {{
        {"physicslibrary", true},              // 0
        {"physicssfxeventasset", true},        // 1
        {"physicsvfxeventasset", true},        // 2
        {"physicsasset", true},                // 3
        {"physicsfxpipeline", true},           // 4
        {"physicsfxshape", true},              // 5
        {"physicsdebugdata", true},            // 6
        {"xanim", true},                       // 7
        {"xmodelsurfs", true},                 // 8
        {"xmodel", true},                      // 9
        {"mayhem", true},                      // 10
        {"material", true},                    // 11
        {"computeshader", true},               // 12
        {"tileshader", true},                  // 13
        {"libshader", true},                   // 14
        {"vertexshader", true},                // 15
        {"hullshader", true},                  // 16
        {"domainshader", true},                // 17
        {"pixelshader", true},                 // 18
        {"serializedshader", true},            // 19
        {"techset", true},                     // 20
        {"image", true},                       // 21
        {"soundglobalvolmod", true},           // 22
        {"soundglobalentchannel", true},       // 23
        {"soundglobalcontext", true},          // 24
        {"soundglobalwhizby", true},           // 25
        {"soundglobalbulletcrack", true},      // 26
        {"soundglobalperk", true},             // 27
        {"soundglobalocclusion", true},        // 28
        {"soundglobalsurfaceinfo", true},      // 29
        {"soundglobalcurve", true},            // 30
        {"soundglobaldoppler", true},          // 31
        {"soundglobalshapecone", true},        // 32
        {"soundglobalfutz", true},             // 33
        {"soundglobalsendeffect", true},       // 34
        {"soundglobalnametable", true},        // 35
        {"soundglobalfactiontable", true},     // 36
        {"soundbank", true},                   // 37
        {"soundbank_merge", true},             // 38
        {"soundbanktransient", true},          // 39
        {"col_map", true},                     // 40
        {"com_map", true},                     // 41
        {"glass_map", true},                   // 42
        {"aipaths", true},                     // 43
        {"navmesh", true},                     // 44
        {"tacgraph", true},                    // 45
        {"airegiongraphs", true},              // 46
        {"map_ents", true},                    // 47
        {"map_ents_trzone", true},             // 48
        {"fx_map", true},                      // 49
        {"gfx_map", true},                     // 50
        {"gfx_map_trzone", true},              // 51
        {"iesprofile", true},                  // 52
        {"lightdef", true},                    // 53
        {"gradingclut", true},                 // 54
        {"fogspline", true},                   // 55
        {"animclass", true},                   // 56
        {"playeranim", true},                  // 57
        {"gesture", true},                     // 58
        {"localize", true},                    // 59
        {"attachment", true},                  // 60
        {"weapon", true},                      // 61
        {"vfx", true},                         // 62
        {"impactfx", true},                    // 63
        {"surfacefx", true},                   // 64
        {"aitype", true},                      // 65
        {"character", true},                   // 66
        {"xmodelalias", true},                 // 67
        {"rawfile", true},                     // 68
        {"gscobj", true},                      // 69
        {"gscgdb", true},                      // 70
        {"stringtable", true},                 // 71
        {"ddl", true},                         // 72
        {"tracer", true},                      // 73
        {"vehicle", true},                     // 74
        {"netconststrings", true},             // 75
        {"luafile", true},                     // 76
        {"scriptable", true},                  // 77
        {"vectorfield", true},                 // 78
        {"particlesimanimation", true},        // 79
        {"streaminginfo", true},               // 80
        {"laser", true},                       // 81
        {"gameprops", true},                   // 82
        {"materialstandard", true},            // 83
        {"beam", true},                        // 84
        {"ttf", true},                         // 85
        {"suit", true},                        // 86
        {"suitanimpackage", true},             // 87
        {"camera", true},                      // 88
        {"hudoutline", true},                  // 89
        {"rumble", true},                      // 90
        {"rumblegraph", true},                 // 91
        {"animpkg", true},                     // 92
        {"sfxpkg", true},                      // 93
        {"vfxpkg", true},                      // 94
        {"footstepvfx", true},                 // 95
        {"behaviortree", true},                // 96
        {"behaviorsequencer", true},           // 97
        {"sightconfig", true},                 // 98
        {"sightconfigtemplate", true},         // 99
        {"aianimset", true},                   // 100
        {"aiasm", true},                       // 101
        {"proceduralbones", true},             // 102
        {"dynamicbones", true},                // 103
        {"proceduralblendweights", true},      // 104
        {"reticle", true},                     // 105
        {"xanimcurve", true},                  // 106
        {"coverselector", true},               // 107
        {"enemyselector", true},               // 108
        {"clientcharacter", true},             // 109
        {"clothasset", true},                  // 110
        {"cinematicmotion", true},             // 111
        {"accessory", true},                   // 112
        {"locdmgtable", true},                 // 113
        {"bulletpenetration", true},           // 114
        {"scriptbundle", true},                // 115
        {"blendspace2d", true},                // 116
        {"xcam", true},                        // 117
        {"camo", true},                        // 118
        {"xcompositemodel", true},             // 119
        {"xmodeldetailcollision", true},       // 120
        {"streamtreeoverride", true},          // 121
        {"keyvaluepairs", true},               // 122
        {"stterrain", true},                   // 123
        {"vhmdata", true},                     // 124
        {"vtm_surfacemapsdata", true},         // 125
        {"collisiontile", true},               // 126
        {"execution", true},                   // 127
        {"carryobject", true},                 // 128
        {"soundbanklist", true},               // 129
        {"weaponaccuracy", true},              // 130
        {"decalvolumematerial", true},         // 131
        {"decalvolumemask", true},             // 132
        {"dynentitylist", true},               // 133
        {"fx_map_trzone", true},               // 134
        {"volumetricheightmap", true},         // 135
        {"dlogschema", true},                  // 136
        {"edgelist", true},                    // 137
        {"standaloneumbratome", true},         // 138
        {"xboneset", true},                    // 139
        {"ragdollasset", true},                // 140
        {"physicsbonegraph", true},            // 141
        {"curve", true},                       // 142
        {"skeletonconstraints", true},         // 143
        {"triggereffect", true},               // 144
        {"weapontrigger", true},               // 145
        {"volumetriccloud", true},             // 146
        {"codcasterdata", true},               // 147
        {"watersystem", true},                 // 148
        {"waterbuoyancy", true},               // 149
        {"keybinds", true},                    // 150
        {"calloutmarkerping", true},           // 151
        {"lightstate", true},                  // 152
        {"radianttelemetry", true},            // 153
        {"aimarkup", true},                    // 154
        {"aimarkup_generated", true},          // 155
        {"scenario", true},                    // 156
        {"ai_interaction", true},              // 157
        {"mapvoxelizedstateformat", true},     // 158
        {"watervis", true},                    // 159
        {"gametype", true},                    // 160
        {"gametypetable", true},               // 161
        {"sndmodifier", true},                 // 162
        {"weaponblueprint", true},             // 163
        {"attachmentblueprint", true},         // 164
        {"movingplatform", true},              // 165
        {"hwconfig", true},                    // 166
        {"timelapsesky", true},                // 167
        {"hwconfiguratorinfo", true},          // 168
        {"objectivedata", true},               // 169
        {"font", true},                        // 170
        {"motionmatchingfeatures", true},      // 171
        {"motionmatchingset", true},           // 172
        {"gametypestatdata", true},            // 173
        {"fonticon", true},                    // 174
        {"calloutmarkerpingwheel", true},      // 175
        {"hwconfigvar", true},                 // 176
        {"zivart", true},                      // 177
        {"movie", true},                       // 178
        {"mapinfo", true},                     // 179
        {"maptable", true},                    // 180
        {"achievement", true},                 // 181
        {"achievementlist", true},             // 182
        {"materialdebugdata", true},           // 183
        {"scriptablevariant", true},           // 184
        {"leagueplayseasons", true},           // 185
        {"settingcontext", true},              // 186
        {"ai_eventlist", true},                // 187
        {"soundevent", true},                  // 188
        {"calloutmarkerpingmetadata", true},   // 189
        {"project", true},                     // 190
        {"projecttable", true},                // 191
        {"gamemode", true},                    // 192
        {"sndasset", true},                    // 193
        {"gfxumbratome", true},                // 194
        {"audiovisualizer", true},             // 195
        {"materialanimationparams", true},     // 196
        {"nameplatesettings", true},           // 197
        {"reactiveaudioparams", true},         // 198
        {"reactivevfxpackage", true},          // 199
        {"materialsfxtable", true},            // 200
        {"footstepsfxtable", true},            // 201
        {"reactivestageset", true},            // 202
        {"foliagesfxtable", true},             // 203
        {"impactsfxtable", true},              // 204
        {"aiimpactvfxtable", true},            // 205
        {"typeinfo", true},                    // 206
        {"handplantsfxtable", true},           // 207
        {"sndtable", true},                    // 208
        {"equipmentsfx", true},                // 209
        {"soundsubmix", true},                 // 210
        {"shock", true},                       // 211
        {"storagefile", true},                 // 212
        {"ecsasset", true},                    // 213
        {"trackerfootstepfx", true},           // 214
        {"playerspawnsettings", true},         // 215
        {"playerspawninfluencer", true},       // 216
        {"soundspeakermap", true},             // 217
        {"reverbpreset", true},                // 218
        {"aishootstyleslist", true},           // 219
        {"operatorlist", true},                // 220
        {"operator", true},                    // 221
        {"operatorskin", true},                // 222
        {"dismemberment", true},               // 223
        {"conversation", true},                // 224
        {"xanimnode", true},                   // 225
        {"sndmodifierset", true},              // 226
        {"sndcurve", true},                    // 227
        {"ttlos", true},                       // 228
        {"materialtintanimationparams", true}, // 229
        {"materialuvanimationparams", true},   // 230
        {"materialcamoanimationparams", true}, // 231
        {"materialanimation", true},           // 232
        {"impactfxtable", true},               // 233
        {"impacttypetoimpactfxtable", true},   // 234
        {"reactiveoperator", true},            // 235
        {"weathervolume", true},               // 236
        {"vehicletrick", true},                // 237
        {"reactiveaudiopackage", true},        // 238
        {"ambientsfxpackage", true},           // 239
        {"objectstoreproject", true},          // 240
        {"objectstoregamemode", true},         // 241
        {"proceduralbonelodsettings", true},   // 242
        {"hwconfigvargroup", true},            // 243
        {"hwconfigtieredgroup", true},         // 244
        {"sndmasterpreset", true},             // 245
        {"materialflipbookparams", true},      // 246
        {"materialuvdistortionparams", true},  // 247
        {"genericblueprint", true},            // 248
        {"downloadgroupset", true},            // 249
    }};
}
