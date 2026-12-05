add_library(qcodex_portable_update STATIC src/portable.cpp src/package.cpp)
add_library(QCoDex::PortableUpdate ALIAS qcodex_portable_update)
target_include_directories(qcodex_portable_update PUBLIC include)
target_link_libraries(qcodex_portable_update PUBLIC QCoDex::Io
    PRIVATE QCoDex::Serialization QCoDex::FileDigests shell32)
set_target_properties(qcodex_portable_update PROPERTIES AUTOMOC OFF AUTOUIC OFF)

add_executable(qcodex_updater WIN32 src/updater.cpp ../resources/qcodex.manifest)
target_link_libraries(qcodex_updater PRIVATE QCoDex::PortableUpdate QCoDex::Serialization comctl32 shell32)
set_target_properties(qcodex_updater PROPERTIES OUTPUT_NAME QCoDex-Updater)

add_executable(qcodex_gui_launcher WIN32 ../entry/portable_launcher.cpp ../resources/qcodex.manifest)
add_executable(qcodex_cmd_launcher ../entry/portable_launcher.cpp ../resources/qcodex.manifest)
target_compile_definitions(qcodex_cmd_launcher PRIVATE QCODEX_CONSOLE_LAUNCHER)
foreach(launcher qcodex_gui_launcher qcodex_cmd_launcher)
    target_link_libraries(${launcher} PRIVATE QCoDex::PortableUpdate shell32)
    target_link_options(${launcher} PRIVATE /ENTRY:wWinMainCRTStartup)
endforeach()
set_target_properties(qcodex_gui_launcher PROPERTIES OUTPUT_NAME QCoDex)
set_target_properties(qcodex_cmd_launcher PROPERTIES OUTPUT_NAME QCoDex-Cmd)
foreach(exe qcodex_updater qcodex_gui_launcher qcodex_cmd_launcher)
    set_target_properties(${exe} PROPERTIES AUTOMOC OFF AUTOUIC OFF
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/portable-tools")
endforeach()
