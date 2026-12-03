#pragma once
#include <cstdint>
#include <cstddef>
// IW FF25 semantic registry / fixed-header readers. Keep the frozen provider
// kinds stable when native registration order grows; new semantic hashes get
// new provider kinds. These IDs are independent of display names and PE enums.
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    struct NativeType {
        std::uint32_t hash, kind;
    };
    inline constexpr std::uint32_t image_kind = 14;
    // 413 remains the existing asset-list dispatch sentinel.
    inline constexpr std::uint32_t scoreboard_data_kind = 414;
    inline constexpr std::uint32_t vehicle_fall_behavior_kind = 415;
    inline constexpr std::uint32_t game_mode_dictionary_kind = 416;
    inline constexpr std::uint32_t sound_tag_registry_kind = 417;
    inline constexpr std::uint32_t sound_tag_package_kind = 418;
    inline constexpr std::uint32_t sound_hdr_envelope_kind = 419;
    inline constexpr std::uint32_t edge_filter_kind = 420;
    inline constexpr std::uint32_t map_circle_template_kind = 421;
    inline constexpr std::uint32_t map_editor_part_list_kind = 422;
    inline constexpr std::uint32_t map_editor_part_kind = 423;
    inline constexpr NativeType native_types[] = {
        {0x35ad7ff9, 0},                          // physicssfxeventasset
        {0x8bb5fcda, 1},                          // physicsvfxeventasset
        {0xfc868746, 2},                          // physicsasset
        {0x2a8801fa, 3},                          // physicsfxpipeline
        {0x0aa295d1, 4},                          // physicsfxshape
        {0x60e3b3c5, 5},                          // physicsdebugdata
        {0x622d3ebe, 6},                          // xanim
        {0xc69eb639, 7},                          // xmodelsurfs
        {0xddc67364, 8},                          // xmodel
        {0xb6e10510, 9},                          // mayhem
        {0xd2e4d060, 10},                         // material
        {0xe429f793, 11},                         // computeshader
        {0x631e2bad, 12},                         // libshader
        {0x6bbae577, 13},                         // techset
        {0xb35135fa, image_kind},                 // image
        {0x97258a70, 15},                         // soundglobalvolmod
        {0x611a65b3, 16},                         // soundglobalentchannel
        {0x038c79e2, 17},                         // soundglobalcontext
        {0xeb182102, 18},                         // soundglobalwhizby
        {0xfd038743, 19},                         // soundglobalbulletcrack
        {0xb0ac57bc, 20},                         // soundglobalocclusion
        {0x0341aaa6, 21},                         // soundglobalsurfaceinfo
        {0xf187861a, 22},                         // soundglobalcurve
        {0xa6148899, 23},                         // soundglobaldoppler
        {0x54e250c4, 24},                         // soundglobalnametable
        {0x12ada8f8, 25},                         // soundglobalweaponreflect
        {0x2d0f979a, 26},                         // soundbank
        {0x58a04714, 27},                         // soundbanktransient
        {0x523e0214, 28},                         // col_map
        {0xcf845943, 29},                         // com_map
        {0x050b2ae9, 30},                         // world_event_data
        {0x048b3e62, 31},                         // glass_map
        {0x707aca71, 32},                         // aipaths
        {0xe5e5ba3b, 33},                         // navmesh
        {0xd277b5ad, 34},                         // tacgraph
        {0xaca3479b, 35},                         // map_game_objects
        {0x88ad3627, 36},                         // map_fx_objects
        {0x0b58661c, 37},                         // map_ents
        {0x8569688d, 38},                         // map_ents_trzone
        {0x74aaf39d, 39},                         // map_spawn_points
        {0xefa6452a, 40},                         // fx_map
        {0x02dbd7a1, 41},                         // gfx_map
        {0x4bc2bdfe, 42},                         // gfx_map_trzone
        {0x001db865, 43},                         // iesprofile
        {0xfa9bed81, 44},                         // gradingclut
        {0x455a28be, 45},                         // fogspline
        {0x4a38de3b, 46},                         // pbgbloom
        {0xd350796b, 47},                         // pbgcurve
        {0x33164947, 48},                         // pbgcolor
        {0x73c21f96, 49},                         // pbgeffects
        {0x058f44ae, 50},                         // atmosphericfog
        {0x9d2649d3, 51},                         // volumetricfog
        {0x7e24a3f4, 52},                         // pbgpostfxbundle
        {0x0aa769f4, 53},                         // pbgpostfxbundlenvt
        {0x655cb894, 54},                         // gesture
        {0x2f640f0a, 55},                         // localize
        {0xa5cb7c68, 56},                         // attachment
        {0x6f332041, 57},                         // weapon
        {0xb10e2d1e, 58},                         // particlesystem
        {0x537e96a2, 59},                         // surfacefx
        {0xe5023ce7, 60},                         // aitype
        {0x8b3aa710, 61},                         // character
        {0xb5da7e20, 62},                         // xmodelalias
        {0x3d578c37, 63},                         // rawfile
        {0x335a9d59, 64},                         // gscobj
        {0xca4dca9f, 65},                         // gscgdb
        {0x0121073c, 66},                         // stringtable
        {0xed5bfc1b, 67},                         // ddl
        {0x4fc08954, 68},                         // tracer
        {0x71cd882f, 69},                         // vehicle
        {0xba632397, 70},                         // netconststrings
        {0x766d0767, 71},                         // luafile
        {0xf79e193a, 72},                         // luadebugfile
        {0x80c062ee, 73},                         // scriptable
        {0x0129fd46, 74},                         // vectorfield
        {0x67e41d1c, 75},                         // particlesimanimation
        {0xe4ea2a5f, 76},                         // streaminginfo
        {0x9dac718c, 77},                         // laser
        {0x9cd49bbb, 78},                         // gameprops
        {0xb9d1c165, 79},                         // materialstandard
        {0xb72b38e9, 80},                         // ttf
        {0x2e2f8980, 81},                         // suit
        {0x66e75bdb, 82},                         // suitanimpackage
        {0x9ebe984e, 83},                         // camera
        {0xa513be88, 84},                         // hudoutline
        {0xb729a8b4, 85},                         // rumble
        {0xba545088, 86},                         // rumblegraph
        {0xacf77102, 87},                         // animpkg
        {0x6c81478e, 88},                         // sfxpkg
        {0x0c70971f, 89},                         // vfxpkg
        {0xfebd7d69, 90},                         // footstepvfx
        {0x126764eb, 91},                         // behaviortree
        {0xef08b4e4, 92},                         // behaviorsequencer
        {0xf1d90568, 93},                         // sightconfig
        {0x0fe686d2, 94},                         // sightconfigtemplate
        {0x36f66292, 95},                         // aiasm
        {0x204c1f55, 96},                         // proceduralbones
        {0x0cb44e71, 97},                         // dynamicbones
        {0x62c95717, 98},                         // reticle
        {0xcec36491, 99},                         // xanimcurve
        {0xf6465915, 100},                        // coverselector
        {0x612d214c, 101},                        // battlechattertree
        {0xb275b034, 102},                        // battlechatterevent
        {0x37e2219a, 103},                        // enemyselector
        {0xfbf10429, 104},                        // clientcharacter
        {0xd05348cd, 105},                        // clothasset
        {0xfae9f8dc, 106},                        // cinematicmotion
        {0x456d61d9, 107},                        // accessory
        {0xab0f91f1, 108},                        // locdmgtable
        {0xd5ed6fab, 109},                        // bullet_penetration
        {0xc8f5d7e2, 110},                        // scriptbundle
        {0x958d4d60, 111},                        // blendspace2d
        {0x2c171f6e, 112},                        // xcam
        {0x90ef0ef9, 113},                        // camo
        {0xf2af5147, 114},                        // xcompositemodel
        {0x9595efff, 115},                        // xmodeldetailcollision
        {0xa81eed66, 116},                        // keyvaluepairs
        {0x77f1b323, 117},                        // stterrain
        {0xfbec5dca, 118},                        // vhmdata
        {0x188b37fe, 119},                        // vtmdata
        {0xd1f7433b, 120},                        // collisiontile
        {0x6cf1df55, 121},                        // execution
        {0x9e865d67, 122},                        // carryobject
        {0x5e262256, 123},                        // soundbanklist
        {0x340e84e8, 124},                        // weaponaccuracy
        {0x92fcdf29, 125},                        // decalvolumematerial
        {0xe6e4f168, 126},                        // decalvolumemask
        {0x41975253, 127},                        // dynentitylist
        {0xe9e6c843, 128},                        // fx_map_trzone
        {0x3eaf4588, 129},                        // volumetricheightmap
        {0xdd55ba44, 130},                        // dlogschema
        {0x547a11e4, 131},                        // edgelist
        {0x213b61ec, 132},                        // standaloneumbratome
        {0xacb1d75b, 133},                        // xboneset
        {0x43378c48, 134},                        // ragdollasset
        {0xa4b8ac98, 135},                        // physicsbonegraph
        {0x99380614, 136},                        // curve
        {0x84465ce2, 137},                        // skeletonconstraints
        {0x1f147386, 138},                        // triggereffect
        {0x4f113f67, 139},                        // weapontrigger
        {0x3ded151a, 140},                        // volumetriccloud
        {0x4259042d, 141},                        // codcasterdata
        {0x3a37dc51, 142},                        // watersystem
        {0x2eaa1b76, 143},                        // waterbuoyancy
        {0x82d6dcb0, 144},                        // keybinds
        {0xd4a3d595, 145},                        // calloutmarkerping
        {0x1a54a0c0, 146},                        // lightstate
        {0xfd65c353, 147},                        // radianttelemetry
        {0x101e6487, 148},                        // aimarkup
        {0x3d54fc29, 149},                        // aimarkup_generated
        {0xedb15a2f, 150},                        // scenario
        {0xba4a28c8, 151},                        // ai_interaction
        {0xff179235, 152},                        // mapvoxelizedstateformat
        {0xaecd1016, 153},                        // watervis
        {0x5e0b3bdf, 154},                        // gametype
        {0xc0081331, 155},                        // gametypetable
        {0x05018ac9, 156},                        // sndmodifier
        {0x93438d7c, 157},                        // weaponblueprint
        {0x510c4103, 158},                        // attachmentblueprint
        {0x1007ae78, 159},                        // movingplatform
        {0xe259294e, 160},                        // hwconfig
        {0xf4a4eb62, 161},                        // timelapsesky
        {0x267ecde1, 162},                        // hwconfiguratorinfo
        {0x5aebcb20, 163},                        // objectivedata
        {0x274e1290, 164},                        // font
        {0x4eed596f, 165},                        // motionmatchingfeatures
        {0xca0b5588, 166},                        // motionmatchingset
        {0x3443fb75, 167},                        // gametypestatdata
        {0x521cde51, 168},                        // fonticon
        {0xfa44d9cc, 169},                        // calloutmarkerpingwheel
        {0xaf147c8b, 170},                        // zivart
        {0xaef39ccf, 171},                        // movie
        {0xa8a15009, 172},                        // mapinfo
        {0xbc2cd34b, 173},                        // maptable
        {0xb9024458, 174},                        // achievement
        {0x34eccaa0, 175},                        // achievementlist
        {0xef57ab2f, 176},                        // materialdebugdata
        {0xa2e69d4f, 177},                        // scriptablevariant
        {0x17aad66c, 178},                        // leagueplayseasons
        {0xb93e0b12, 179},                        // settingcontext
        {0xee6b6d50, 180},                        // ai_eventlist
        {0x9d3b176c, 181},                        // soundevent
        {0xca05ca10, 182},                        // calloutmarkerpingmetadata
        {0xf4bd82be, 183},                        // project
        {0x43e669d2, 184},                        // projecttable
        {0xddeddc60, 185},                        // gamemode
        {0x91df41b0, 186},                        // sndasset
        {0xfc62d57e, 187},                        // gfxumbratome
        {0xa9b26a9d, 188},                        // audiovisualizer
        {0x77872d54, 189},                        // materialanimationparams
        {0x7d6295db, 190},                        // nameplatesettings
        {0xb8dabf92, 191},                        // reactiveaudioparams
        {0x0986acb2, 192},                        // reactivevfxpackage
        {0x17ff50d1, 193},                        // materialsfxtable
        {0xd503bee2, 194},                        // footstepsfxtable
        {0xfff1115c, 195},                        // reactivestageset
        {0xade5c986, 196},                        // impactsfxtable
        {0x78fb1bd1, 197},                        // aiimpactvfxtable
        {0x9c0630bd, 198},                        // typeinfo
        {0xc60bdef0, 199},                        // handplantsfxtable
        {0x735b5644, 200},                        // sndtable
        {0xe80a5a12, 201},                        // equipmentsfx
        {0xcd348e20, 202},                        // soundsubmix
        {0x819fee00, 203},                        // storagefile
        {0xbfbf0d3a, 204},                        // ecsasset
        {0xe3f02007, 205},                        // trackerfootstepfx
        {0xe06c7e34, 206},                        // playerspawninfluencer
        {0x36427331, 207},                        // soundspeakermap
        {0x9aa1ff1e, 208},                        // reverbpreset
        {0xc9e1e8cc, 209},                        // aishootstyleslist
        {0x53024259, 210},                        // operatorlist
        {0xfbd4eefd, 211},                        // operator
        {0xbd087a40, 212},                        // operatorskin
        {0x69aabd6d, 213},                        // dismemberment
        {0x37e6ca06, 214},                        // conversation
        {0x96df062a, 215},                        // xanimnode
        {0x62a3e69b, 216},                        // sndcurve
        {0x43b2a87d, 217},                        // ttlos
        {0x0670253b, 218},                        // materialtintanimationparams
        {0x2b4a9c49, 219},                        // materialuvanimationparams
        {0x060eec44, 220},                        // materialcamoanimationparams
        {0x34c9410e, 221},                        // materialanimation
        {0x3e2c3adb, 222},                        // impactfxtable
        {0x99784852, 223},                        // impacttypetoimpactfxtable
        {0x14fb644a, 224},                        // reactiveoperator
        {0x5a789f96, 225},                        // vehicletrick
        {0x23d0196c, 226},                        // reactiveaudiopackage
        {0x22a9fb36, 227},                        // ambientsfxpackage
        {0x327c53e8, 228},                        // objectstoreproject
        {0x9f9bce16, 229},                        // objectstoregamemode
        {0x08204c0e, 230},                        // proceduralbonelodsettings
        {0x1637c89d, 231},                        // genericblueprint
        {0x1ecd673e, 232},                        // hwconfigtieredgroup
        {0x6b7b475f, 233},                        // soundcone
        {0x53d82475, 234},                        // sndmasterpreset
        {0xced26932, 235},                        // sndfilter
        {0x622d571b, 236},                        // sndfutz
        {0x3f7c4f42, 237},                        // xanimtree
        {0xd436b374, 238},                        // socialplayerprofile
        {0xad8ae19d, 239},                        // localizeassetentrydev
        {0x8e36a06e, 240},                        // mldeformer
        {0x7423b773, 241},                        // mldeformerbinding
        {0xae06a6a6, 242},                        // xanimparammodifier
        {0xdcc0081e, 243},                        // aispline
        {0x5ad01cc3, 244},                        // emote
        {0xa10f456f, 245},                        // emotetransient
        {0x3659bb6d, 246},                        // worldmodelattachment
        {0x666c8c1c, 247},                        // materialflipbookparams
        {0x737eab32, 248},                        // materialuvdistortionparams
        {0x1418c47f, 249},                        // chroma
        {0xa1da490b, 250},                        // vehicletunables
        {0xca7de3fc, 251},                        // sndweaponreflectiondeltatweaks
        {0xde223ba0, 252},                        // sndadsr
        {0xa1cfa657, 253},                        // sndbreathstate
        {0x97532e6a, 254},                        // vehicleblueprint
        {0xbf950eea, 255},                        // charcollbounds
        {0x36404793, 256},                        // weather
        {0xd8ef0ee4, 257},                        // weatherstate
        {0x1f1260c3, 258},                        // weathermap
        {0xca28fc07, 259},                        // weathertile
        {0x4558bf6d, 260},                        // sndtimescale
        {0x705bd774, 261},                        // sndreverb
        {0xff74868e, 262},                        // aiobstacle
        {0x3b96486a, 263},                        // spray
        {0xadeddc09, 264},                        // sndocclusion
        {0x5861f846, 265},                        // sndadsrzone
        {0xc69c1dc6, 266},                        // xanimset
        {0x52d3b61b, 267},                        // xanimsetstate
        {0xc3fd9dc2, 268},                        // xanimsetalias
        {0xe68e09d6, 269},                        // xanimsetparameters
        {0xcf6cdcb6, 270},                        // grounddeformationvis
        {0x2bc97a07, 271},                        // aibcsoundaliastable
        {0xdfc1f89d, 272},                        // airoutine
        {0xd6505728, 273},                        // aiactionsettings
        {0x0647adb0, 274},                        // sndacoustics
        {0x95658ac7, 275},                        // scriptbrushmodel
        {0x02492530, 276},                        // weathersurfacetypemapping
        {0x667d68b7, 277},                        // compassdata
        {0x6b185fb8, 278},                        // shockwave
        {0x940142e9, 279},                        // bonetoggleparams
        {0x771d321b, 280},                        // playerlookatprofile
        {0x9911c8c9, 281},                        // weatherenvironmentsfxpackage
        {0x57edf41f, 282},                        // ai_token_collections
        {0x665583ac, 283},                        // ai_token_definitions
        {0x14d6238e, 284},                        // ai_token_stealing_definitions
        {0x0a8b05b7, 285},                        // ai_token_types
        {0x006960a4, 286},                        // posematchingtransitionset
        {0x98c74be0, 287},                        // posematchingasmconfig
        {0x9b0da8dc, 288},                        // deployableweaponconfig
        {0xf5b51d13, 289},                        // aianimsettings
        {0x287643c4, 290},                        // parachutedata
        {0x48a4d4e0, 291},                        // downloadgroupset
        {0x1e08df10, 292},                        // sndambient
        {0x54b2b258, 293},                        // sndambientelement
        {0x54583802, 294},                        // sndfullocclusion
        {0x36858864, 295},                        // weatherimpactsfxtable
        {0xb479d416, 296},                        // indexedlisttype
        {0x0ba1c4ae, 297},                        // footstepsfxoverride
        {0x09a507ff, 298},                        // volumetricsmokesettings
        {0x0b0b62d6, 299},                        // timeline
        {0xa353951b, 300},                        // radar
        {0xf38fff61, 301},                        // ikparameters
        {0x6e3ea016, 302},                        // indoorexclusiontile
        {0x23f97951, 303},                        // contraildata
        {0x517222c4, 304},                        // vehleanoutanimcurveset
        {0x7306447f, 305},                        // visionset
        {0xe15aeae9, 306},                        // objectstoretitleidgroup
        {0xb5de7a6e, 307},                        // sndzoneweather
        {0x2e8b230b, 308},                        // weatherprecipitationsfxpackage
        {0xf56cf5ec, 309},                        // gobo
        {0x8e4e4882, 310},                        // footstepsurfacetable
        {0x89f077a1, 311},                        // weatherdistantsfxpackage
        {0x79adad38, 312},                        // hyperpose
        {0xdee43fe0, 313},                        // iktarget
        {0x59796761, 314},                        // sndmusicset
        {0x4e83dd5a, 315},                        // physicsmateriallibrary
        {0x38b44e16, 316},                        // physicsbodyqualitylibrary
        {0xdce66ab8, 317},                        // physicsmotionpropertieslibrary
        {0x6b2e837e, 318},                        // impulsemotion
        {0x07e1f8c5, 319},                        // weatherwind
        {0x553c69bc, 320},                        // bestplaycam
        {0x39f2c9fe, 321},                        // aidebugdata
        {0xf12abfc7, 322},                        // bonefollowermappinggraph
        {0x46dfc032, 323},                        // soundbankpackage
        {0xe0bc0f85, 324},                        // botbtconstants
        {0xdde32d65, 325},                        // dismembermenttype
        {0xf138015c, 326},                        // deatheffect
        {0xb9aae6ea, 327},                        // weathersoundthresholds
        {0x80afe22f, 328},                        // sndocclusionsetting
        {0x49656c83, 329},                        // weaponsndreflectionzone
        {0x1f66398e, 330},                        // weaponsndreflections
        {0xf4c010a7, 331},                        // objectstoreddlconfig
        {0xda1f0e2e, 332},                        // objectstoreddlconfiggroup
        {0xd3e213b0, 333},                        // grappleweapontunables
        {0x5bb9b4b7, 334},                        // unlockfeedconfig
        {0xea597c2e, 335},                        // cinematicscene
        {0xfcdf66c3, 336},                        // customdamagepattern
        {0x9c15ac38, 337},                        // objective
        {0xcbf95fd5, 338},                        // codcasterteamcustomization
        {0x217343a9, 339},                        // hyperposeasmasset
        {0x1f803c21, 340},                        // weapontunables
        {0x8810f28e, 341},                        // bulletpenetrationset
        {0xaec1b09f, 342},                        // lensflare
        {0x83b26e49, 343},                        // mlmodel
        {0xa874340b, 344},                        // assetstreamcollection
        {0x7cbd720f, 345},                        // sndvolmod
        {0x93ccc87e, 346},                        // importsettingconfig
        {0x81f11e1e, 347},                        // omnvar
        {0xff7fa817, 348},                        // whizbysfx
        {0x39eea9f3, 349},                        // sndcontext
        {0xeae24394, 350},                        // bulletcracksfx
        {0xe4525415, 351},                        // heatmapradar
        {0x50861f36, 352},                        // unlockfeeditem
        {0xecc6acff, 353},                        // codcastergameplaystat
        {0x93cc0328, 354},                        // sndchannels
        {0x8c8d7d2a, 355},                        // omnvarlist
        {0x6480a08e, 356},                        // materialfloattable
        {0x85eae90d, 357},                        // hyperposegamefeatures
        {0x66751994, 358},                        // xanimpayload
        {0xbfa898f0, 359},                        // grenadeutilityspec
        {0x662dabcd, 360},                        // spatialcinematics
        {0xec789766, 361},                        // footstepdecaldescription
        {0x5dc3deaf, 362},                        // vehiclerevsfx
        {0x1f845239, 363},                        // foliagesfxtable
        {0x54e051b8, 364},                        // foliagevfxtable
        {0x3239f527, 365},                        // turretshootstyle
        {0x4307d9d8, 366},                        // foliageimpactfxtable
        {0xe8fe0649, 367},                        // foliageimpactfxsettings
        {0x0f5c4da3, 368},                        // builddigest
        {0x5eba330b, 369},                        // streamtreeasset
        {0xb6f03cdd, 370},                        // perk
        {0xee6be7b7, 371},                        // gunnyarchetype
        {0xb5ca58fc, 372},                        // weatherlayer
        {0xa5a46d70, 373},                        // bloodtraildecaldescription
        {0xb8a51349, 374},                        // pathdatatools
        {0xdb7da88c, 375},                        // weatherlayermask
        {0x29c39002, 376},                        // gamemodeinit
        {0xd2a0f0a4, 377},                        // projectinit
        {0xbeafb199, 378},                        // fastfilemodule
        {0x7527fdc1, 379},                        // hwconfiggroup
        {0xa61a59d7, 380},                        // glassmaterialsettings
        {0x30c95b2a, 381},                        // socullingocclusion
        {0x09cd084b, 382},                        // gpudatabuffer
        {0x88dbc9b6, 383},                        // visualscript
        {0x7ec08b29, 384},                        // gamemodefeatureflags
        {0xe5f9fa4a, 385},                        // gamemodescenario
        {0xf15cd388, 386},                        // weaponarchetype
        {0x38c5b4d4, 387},                        // notifgroup
        {0xf8e761bf, 388},                        // operatorvoicepackage
        {0xaf4784b2, 389},                        // rgblogitechprofile
        {0x6c97a70e, 390},                        // virtualcutoutmap
        {0x8cb3284d, 391},                        // indexedlisttypedev
        {0x407a721e, 392},                        // weathersettings
        {0xb0052637, 393},                        // sndbreathsettings
        {0x2305eece, 394},                        // serverculling
        {0x15a2f5ed, 395},                        // hwconfigregistry
        {0x664915bf, 396},                        // xlens
        {0x572f3457, 397},                        // sndhdrsettings
        {0xb585e625, 398},                        // sndhdrloudness
        {0x00c98c9e, 399},                        // weaponwearable
        {0xb9f6d640, 400},                        // operatorbonesync
        {0x2177c2f2, 401},                        // metabonelist
        {0x6963df7f, 402},                        // sndtagmanager
        {0x11c957e9, 403},                        // threattype
        {0x2ccb8b68, 404},                        // firereactiveentspackage
        {0x4513bb48, 405},                        // sndprojectsettings
        {0x832cc107, 406},                        // shaderdebugdata
        {0xe7134d8b, 407},                        // glasscollisionworld
        {0x57791aa3, 408},                        // perlinnoise
        {0x69864dc2, 409},                        // playerspawnsettings
        {0xaaf77331, 410},                        // shock
        {0xa0f95702, 411},                        // spikeprofilerconfig
        {0x48f4cdc9, 412},                        // spikeprofilersettings
        {0x11150e63, scoreboard_data_kind},       // scoreboarddata
        {0x6ab635f8, vehicle_fall_behavior_kind}, // vehiclefallbehavior
        {0x8c984324, game_mode_dictionary_kind},  // gamemodedictionary
        {0xf3768907, sound_tag_registry_kind},    // sndtagregistry
        {0x19b2b5f0, sound_tag_package_kind},     // sndtagpackage
        {0x62972872, sound_hdr_envelope_kind},    // sndhdrenvelope
        {0x23c7d55e, edge_filter_kind},           // edgefilter
        {0x2c5b515b, map_circle_template_kind},   // mapcircletemplate
        {0xbdfcec6d, map_editor_part_list_kind},  // mapeditorpartlist
        {0xf8f73e81, map_editor_part_kind},       // mapeditorpart
    };
    struct LeafLayout {
        std::uint32_t kind;
        std::size_t size;
        std::uint32_t rva;
        std::size_t alternate_size = 0;
        /// @brief 已核验无子读取的第三种完整标量根大小；0 表示没有声明。
        std::size_t expanded_size = 0;
    };
    inline constexpr LeafLayout leaves[] = {
        {100, 248, 0x1E762E0, 256, 264}, // complete scalar root, no child loaders
        {49, 86640, 0x1E34B00},
        {3, 56, 0x1E8AEA0},
        {20, 8, 0x1EC2CB0},
        {21, 1536, 0x1EC3130},
        {48, 848, 0x1E33F60},
        {86, 144, 0x1DCE540},
        {103, 168, 0x1E17730},
        {108, 96, 0x1E5D340},
        {138, 24, 0x1DDFEC0},
        {183, 16, 0x1E96D20},
        {207, 1936, 0x1EBA630},
        {227, 16, 0x1DD5820},
        {230, 16, 0x1E968A0},
        {233, 80, 0x1EBABE0},
        {251, 112, 0x1ECB500},
        {255, 128, 0x1DFAD20},
        {261, 96, 0x1EC91C0},
        {276, 4104, 0x1F0B7F0},
        {279, 48, 0x1DF2840},
        {280, 48, 0x1E94440},
        {301, 48, 0x1E527D0},
        {306, 144, 0x1E7A1B0},
        {307, 16, 0x1ECBA00},
        {308, 56, 0x1EEFA80},
        {310, 72, 0x1E203B0},
        {311, 120, 0x1F08DA0},
        {313, 80, 0x1E52C50},
        {319, 96, 0x1F08790},
        {320, 16, 0x1DF0560},
        {327, 48, 0x1F08A60},
        {328, 128, 0x1EBAEB0, 136}, // complete scalar root at 0x1D4F240
        {332, 16, 0x1E78FA0},
        {333, 152, 0x1E4ACF0, 160, 176}, // scalar roots; 0x2078300 reads 176B with no child loaders
        {341, 56, 0x1DF7860},
        {345, 16, 0x1ECAE90},
        {348, 304, 0x1F03840},
        {350, 136, 0x1DF6DD0},
        {356, 272, 0x1E6AF10},
        {363, 224, 0x1E1CDB0, 232}, // complete scalar root at 0x1E88C80
        {367, 72, 0x1E1C6F0},
        {375, 888, 0x1DFBB80},
        {380, 16, 0x1E49A30},
        {384, 40, 0x1E25950},
        {385, 24, 0x1E26680},
        {387, 16, 0x1E785D0},
        {392, 152, 0x1E3FF90, 632}, // complete scalar root at 0x1F85C20
        {396, 5520, 0x1F23230},
        {397, 32, 0x1EC4920, 40}, // complete scalar root at 0x1F38D00
        {398, 24, 0x1EC4400},
        {405, 144, 0x1EC8D40},
        {408, 56, 0x1E563B0},
        {409, 168, 0x1E27B10},
        {410, 200, 0x1EB6A00},
        {411, 40, 0x1ED1E90},
        // The native reader consumes this entire 16-byte root and has no child
        // loaders. Its normal registration still participates in the typed arena.
        {scoreboard_data_kind, 16, 0x1F13CB0},
        {vehicle_fall_behavior_kind, 88, 0x1F65A40},
        {game_mode_dictionary_kind, 32, 0x1E919E0},
        // MP 已从各自当前 dispatcher 核对无私有子读取的固定根。
        {sound_hdr_envelope_kind, 16, 0x1D2BAF0},
        {edge_filter_kind, 352, 0x1C72D40},
        // 两侧各自的当前读取器具有空私有流，不把固定根尾命名为字段。
        {50, 264, 0x1C921F0},
        {51, 152, 0x1C950F0},
        {79, 112, 0x1CCEAB0},
        {195, 672, 0x1E453C0},
        {374, 8, 0x1E36340},
    };
}
