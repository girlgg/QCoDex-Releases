file(READ "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/source.json" qcodex_desktop_inputs)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/source.json")

foreach(dependency IN ITEMS imgui sdl)
    string(JSON archive GET "${qcodex_desktop_inputs}" ${dependency} archive)
    string(JSON expected GET "${qcodex_desktop_inputs}" ${dependency} archive_sha256)
    string(JSON directory GET "${qcodex_desktop_inputs}" ${dependency} directory)
    string(JSON license GET "${qcodex_desktop_inputs}" ${dependency} license)
    qcodex_unpack_dependency(qcodex_${dependency}_source
        ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/${archive}"
        SHA256 "${expected}"
        DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/source"
        PREFIX "${directory}"
        REQUIRED_FILES "${license}")
    set(qcodex_${dependency}_notice "${qcodex_${dependency}_source}/${license}")
endforeach()

function(qcodex_add_sdl)
    set(SDL_SHARED OFF)
    set(SDL_STATIC ON)
    set(SDL_INSTALL OFF)
    set(SDL_TEST_LIBRARY OFF)
    set(SDL_TESTS OFF)
    set(SDL_EXAMPLES OFF)
    set(SDL_RENDER OFF)
    set(SDL_GPU OFF)
    add_subdirectory("${qcodex_sdl_source}" "${CMAKE_CURRENT_BINARY_DIR}/sdl" EXCLUDE_FROM_ALL)
endfunction()
qcodex_add_sdl()

add_library(qcodex_imgui STATIC
    "${qcodex_imgui_source}/imgui.cpp"
    "${qcodex_imgui_source}/imgui_draw.cpp"
    "${qcodex_imgui_source}/imgui_tables.cpp"
    "${qcodex_imgui_source}/imgui_widgets.cpp"
    "${qcodex_imgui_source}/misc/cpp/imgui_stdlib.cpp"
    "${qcodex_imgui_source}/backends/imgui_impl_sdl3.cpp"
    src/native/imgui_vulkan.cpp)
target_link_libraries(qcodex_imgui PRIVATE QCoDex::ProjectOptions)
target_compile_definitions(qcodex_imgui PUBLIC IMGUI_IMPL_VULKAN_NO_PROTOTYPES)
target_include_directories(qcodex_imgui SYSTEM PUBLIC "${qcodex_imgui_source}")
target_link_libraries(qcodex_imgui PUBLIC SDL3::SDL3 PRIVATE QCoDex::VulkanHeaders)
