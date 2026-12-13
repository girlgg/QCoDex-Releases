# Fixed binary OIDN and private OptiX/CUDA driver API headers. No build-time network.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/denoise/source.json" denoise_sources)
foreach(component IN ITEMS oidn optix cuda)
    string(JSON archive GET "${denoise_sources}" ${component} archive)
    string(JSON expected GET "${denoise_sources}" ${component} archive_sha256)
    string(JSON directory GET "${denoise_sources}" ${component} directory)
    qcodex_unpack_dependency(${component}_denoise_root
        ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/denoise/${archive}"
        SHA256 "${expected}"
        DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/denoise/${component}"
        PREFIX "${directory}")
endforeach()
add_library(qcodex_oidn SHARED IMPORTED GLOBAL)
set_target_properties(qcodex_oidn PROPERTIES
    IMPORTED_IMPLIB "${oidn_denoise_root}/lib/OpenImageDenoise.lib"
    IMPORTED_LOCATION "${oidn_denoise_root}/bin/OpenImageDenoise.dll"
    INTERFACE_INCLUDE_DIRECTORIES "${oidn_denoise_root}/include")
target_link_libraries(qcodex_render PRIVATE qcodex_oidn)
target_include_directories(qcodex_render SYSTEM PRIVATE
    "${optix_denoise_root}/include" "${cuda_denoise_root}/include")
set(qcodex_oidn_denoise_root "${oidn_denoise_root}" CACHE INTERNAL "Fixed OIDN deployment root")
set(qcodex_optix_denoise_root "${optix_denoise_root}" CACHE INTERNAL "Fixed OptiX notices root")
set(qcodex_cuda_denoise_root "${cuda_denoise_root}" CACHE INTERNAL "Fixed CUDA notices root")
