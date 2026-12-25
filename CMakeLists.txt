cmake_minimum_required(VERSION 3.22)
project(micropolis360 LANGUAGES C CXX ASM)

set(ENGINE_SOURCES
    engine/allocate.cpp
    engine/animate.cpp
    engine/budget.cpp
    engine/connect.cpp
    engine/disasters.cpp
    engine/evaluate.cpp
    engine/fileio.cpp
    engine/generate.cpp
    engine/graph.cpp
    engine/initialize.cpp
    engine/map.cpp
    engine/message.cpp
    engine/micropolis.cpp
    engine/position.cpp
    engine/power.cpp
    engine/random.cpp
    engine/resource.cpp
    engine/scan.cpp
    engine/sim_main.cpp
    engine/simulate.cpp
    engine/sprite.cpp
    engine/stubs.cpp
    engine/tool.cpp
    engine/traffic.cpp
    engine/update.cpp
    engine/utilities.cpp
    engine/zone.cpp
)

add_library(micropolis_engine STATIC ${ENGINE_SOURCES})
target_include_directories(micropolis_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
set_target_properties(micropolis_engine PROPERTIES CXX_STANDARD 17 CXX_EXTENSIONS ON)
target_compile_options(micropolis_engine PRIVATE -O2 -Wno-unused-parameter -Wno-sign-compare -Wno-unused-variable -Wno-unused-but-set-variable -Wno-deprecated-declarations -Wno-missing-field-initializers)

add_executable(micropolis360
    src/platform_xsdk.cpp
    src/app.cpp
    src/mesh_builder.cpp
    src/textures.cpp
    src/ui.cpp
    src/localization.cpp
    src/audio.cpp
    src/model_library.cpp
)
if(XSDK)
    target_sources(micropolis360 PRIVATE src/ppc_fast.S src/apex_assets.S)
    set_source_files_properties(src/apex_assets.S PROPERTIES COMPILE_FLAGS "-Wa,-I${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_compile_definitions(micropolis360 PRIVATE XSDK_BUILD=1)
    target_include_directories(micropolis360 PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/engine
    )
    target_link_libraries(micropolis360 PRIVATE micropolis_engine)
    set_target_properties(micropolis360 PROPERTIES CXX_STANDARD 17 CXX_EXTENSIONS ON)
    target_compile_options(micropolis360 PRIVATE -O2 -Wall -Wextra -Werror)
    xsdk_add_shaders(micropolis360
        src/shaders/shadow.vert
        src/shaders/shadow.frag
        src/shaders/instanced.vert
        src/shaders/instanced_shadow.vert
        src/shaders/arch.frag
        src/shaders/instanced.frag
        src/shaders/world.vert
        src/shaders/world.frag
        src/shaders/sky.vert
        src/shaders/sky.frag
        src/shaders/ui.vert
        src/shaders/ui.frag
    )
    xsdk_add_xex(micropolis360
        TITLE_ID 0x4D503336
        NAME "Micropolis 360"
        VERSION 1.0.0.0
    )
endif()
