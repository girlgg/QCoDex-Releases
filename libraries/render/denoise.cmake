# Fixed binary OIDN and separately supplied NVIDIA driver API headers.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/denoise/source.json" denoise_sources)
set(QCODEX_OPTIX_ARCHIVE "$ENV{QCODEX_OPTIX_ARCHIVE}" CACHE FILEPATH "NVIDIA OptiX 9.1.0 source archive")
set(QCODEX_CUDA_ARCHIVE "$ENV{QCODEX_CUDA_ARCHIVE}" CACHE FILEPATH "NVIDIA CUDA CUDART 13.0.96 Windows archive")
string(JSON oidn_archive GET "${denoise_sources}" oidn archive)
set(oidn_denoise_archive "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/denoise/${oidn_archive}")
set(optix_denoise_archive "${QCODEX_OPTIX_ARCHIVE}")
set(cuda_denoise_archive "${QCODEX_CUDA_ARCHIVE}")
foreach(component IN ITEMS optix cuda)
    if(NOT EXISTS "${${component}_denoise_archive}")
        string(TOUPPER "${component}" option)
        message(FATAL_ERROR "Set QCODEX_${option}_ARCHIVE to the fixed NVIDIA archive described in docs/dependency-deployment.md.")
    endif()
endforeach()
foreach(component IN ITEMS oidn optix cuda)
    string(JSON expected GET "${denoise_sources}" ${component} archive_sha256)
    string(JSON directory GET "${denoise_sources}" ${component} directory)
    qcodex_unpack_dependency(${component}_denoise_root
        ARCHIVE "${${component}_denoise_archive}"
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
