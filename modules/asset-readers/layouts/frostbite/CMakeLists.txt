add_library(qcodex_asset_readers_frostbite STATIC
    src/directory.cpp
    src/source.cpp
    src/content.cpp
    src/ebx.cpp
    src/ocean.cpp
    src/rfl2.cpp
    src/rfl2_record.cpp
    src/mesh.cpp
    src/cloth.cpp
    src/skeleton.cpp
    src/animation.cpp
    src/texture.cpp
    src/newwave.cpp
    src/ealayer3.cpp
    src/scene.cpp
    src/enlighten.cpp
    src/local_lighting.cpp
    src/equipment_pose.cpp
    src/terrain.cpp
    src/terrain_decals.cpp
    src/shader_state.cpp
    src/expression_shader.cpp
    src/material.cpp)
add_library(QCoDex::AssetReadersFrostbite ALIAS qcodex_asset_readers_frostbite)
target_include_directories(qcodex_asset_readers_frostbite PUBLIC include PRIVATE src)
target_link_libraries(qcodex_asset_readers_frostbite PUBLIC QCoDex::AssetContracts QCoDex::SourceContracts PRIVATE QCoDex::Io QCoDex::Compression QCoDex::Crypto QCoDex::FileDigests QCoDex::Measurement)

target_link_libraries(qcodex_asset_readers_frostbite PRIVATE QCoDex::Sources QCoDex::CatalogContracts QCoDex::PreviewContracts QCoDex::Image QCoDex::Audio qcodex_iw_model bcrypt)
