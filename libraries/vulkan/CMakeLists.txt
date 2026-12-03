add_library(qcodex_vulkan STATIC src/context.cpp src/resources.cpp src/command_batch.cpp src/memory_allocator.cpp src/driver_cache.cpp thirdparty/vma/implementation.cpp)
add_library(QCoDex::Vulkan ALIAS qcodex_vulkan)
target_include_directories(qcodex_vulkan PUBLIC include PRIVATE src thirdparty/vma)
target_compile_definitions(qcodex_vulkan PUBLIC VK_NO_PROTOTYPES VK_USE_PLATFORM_WIN32_KHR)
target_link_libraries(qcodex_vulkan PUBLIC QCoDex::Memory QCoDex::ProjectOptions QCoDex::VulkanHeaders)

target_link_libraries(qcodex_vulkan PUBLIC QCoDex::LocalizationContracts QCoDex::DiagnosticContracts)

target_link_libraries(qcodex_vulkan PRIVATE QCoDex::Measurement)
target_link_libraries(qcodex_vulkan PRIVATE QCoDex::Io)

target_sources(qcodex_vulkan PRIVATE src/acceleration_structure.cpp)

target_sources(qcodex_vulkan PRIVATE src/gpu_measurement.cpp)

if(MSVC)
    set_source_files_properties(thirdparty/vma/implementation.cpp PROPERTIES COMPILE_OPTIONS "/w")
endif()
