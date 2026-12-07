set(PROJECT_NAME plugin)
project(${PROJECT_NAME} VERSION ${CMAKE_PROJECT_VERSION})

add_library(${PROJECT_NAME} STATIC
    plugin.cpp
    plugin_ext_interface.cpp
    params.cpp
    log_source.cpp

    audio/device.cpp
    audio/instr_device.cpp
    audio/instr_device_state.cpp
    audio/instr_device_processing.cpp

    gui/window.cpp
    gui/controller.cpp
    gui/imguix.cpp
    gui/interface.cpp
    gui/instr_interface.cpp
    gui/instr_interface_synths.cpp
    gui/widgets/filter_editor.cpp
    gui/widgets/fade_editor.cpp
    gui/widgets/harmonics_editor.cpp
    gui/widgets/spectrum_editor.cpp
    gui/widgets/wave_editor.cpp
)

target_compile_definitions(${PROJECT_NAME}
    PRIVATE PUGL_STATIC PLUGIN_VERSION="${PROJECT_VERSION}"
)
set_target_properties(${PROJECT_NAME} PROPERTIES
    LANGUAGE CXX
)
target_include_directories(${PROJECT_NAME}
    PRIVATE ../clap/include ..
    PUBLIC include
)
target_link_libraries(${PROJECT_NAME}
    PRIVATE beepbox_synth_static
)

if (CMAKE_C_COMPILER_ID STREQUAL "MSVC")
    # standards-conforming preprocessor
    target_compile_options(${PROJECT_NAME} PRIVATE /Zc:preprocessor)
endif()