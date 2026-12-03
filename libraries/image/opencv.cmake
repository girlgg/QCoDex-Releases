# Only the algorithms and PNG codec used by Image; no configure-time downloads.
file(READ "${PROJECT_SOURCE_DIR}/cmake/dependencies.json" manifest)
string(JSON archive GET "${manifest}" opencv archive)
string(JSON expected GET "${manifest}" opencv archive_sha256)
string(JSON directory GET "${manifest}" opencv directory)
qcodex_unpack_dependency(opencv_root
    ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/opencv/${archive}"
    SHA256 "${expected}"
    DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/source"
    PREFIX "${directory}"
    REQUIRED_FILES CMakeLists.txt LICENSE)
set(BUILD_LIST core,imgproc,imgcodecs CACHE STRING "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
foreach(option IN ITEMS BUILD_TESTS BUILD_PERF_TESTS BUILD_EXAMPLES BUILD_opencv_apps
    BUILD_JAVA BUILD_opencv_python2 BUILD_opencv_python3 BUILD_WITH_STATIC_CRT
    WITH_ADE WITH_IPP WITH_ITT WITH_TBB WITH_OPENMP WITH_PTHREADS_PF
    WITH_OPENCL WITH_CUDA WITH_FFMPEG WITH_GSTREAMER WITH_MSMF WITH_DSHOW WITH_WIN32UI
    WITH_JPEG WITH_TIFF WITH_WEBP WITH_OPENJPEG WITH_JASPER WITH_OPENEXR WITH_AVIF
    WITH_SPNG WITH_IMGCODEC_HDR WITH_IMGCODEC_SUNRASTER WITH_IMGCODEC_PXM WITH_IMGCODEC_PFM
    WITH_IMGCODEC_GIF WITH_IMGCODEC_BMP WITH_IMGCODEC_PIC)
    set(${option} OFF CACHE BOOL "" FORCE)
endforeach()
set(OPENCV_DISABLE_THREAD_SUPPORT ON CACHE BOOL "" FORCE)
set(WITH_PNG ON CACHE BOOL "" FORCE)
set(BUILD_PNG ON CACHE BOOL "" FORCE)
set(BUILD_ZLIB ON CACHE BOOL "" FORCE)
set(OPENCV_FORCE_3RDPARTY_BUILD ON CACHE BOOL "" FORCE)
set(OPENCV_SKIP_PYTHON_LOADER ON CACHE BOOL "" FORCE)
set(OPENCV_SKIP_PYTHON_DETECTION ON CACHE BOOL "" FORCE)
set(OPENCV_DOWNLOAD_TRIES_LIST "" CACHE STRING "" FORCE)
add_subdirectory("${opencv_root}" "${CMAKE_CURRENT_BINARY_DIR}/opencv" EXCLUDE_FROM_ALL)
set_target_properties(qcodex_image PROPERTIES QCODEX_OPENCV_LICENSE "${opencv_root}/LICENSE"
    QCODEX_OPENCV_ROOT "${opencv_root}")
target_include_directories(qcodex_image SYSTEM PRIVATE "${opencv_root}/modules/core/include"
    "${opencv_root}/modules/imgproc/include" "${opencv_root}/modules/imgcodecs/include"
    "${CMAKE_BINARY_DIR}")
target_link_libraries(qcodex_image PRIVATE opencv_core opencv_imgproc opencv_imgcodecs)

# Retain the complete upstream SoftFloat / fdlibm notices embedded in this source.
file(READ "${opencv_root}/modules/core/src/softfloat.cpp" softfloat_source)
string(FIND "${softfloat_source}" "#include" softfloat_notice_end)
string(SUBSTRING "${softfloat_source}" 0 ${softfloat_notice_end} softfloat_notice)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/softfloat-notices.txt" "${softfloat_notice}")
set_property(TARGET qcodex_image PROPERTY QCODEX_OPENCV_SOFTFLOAT_NOTICES
    "${CMAKE_CURRENT_BINARY_DIR}/softfloat-notices.txt")
