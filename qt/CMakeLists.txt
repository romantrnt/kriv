cmake_minimum_required(VERSION 3.21)
project(kriv-qt LANGUAGES CXX)
set(KRIV_VERSION "0.5-qt-preview.3")
find_package(Git QUIET)
if(Git_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE KRIV_REVISION OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(NOT KRIV_REVISION)
    set(KRIV_REVISION "unknown")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets OpenGLWidgets OpenGL Test Svg)
qt_standard_project_setup()

qt_add_executable(kriv-qt
    src/main.cpp src/document.cpp src/plan.cpp src/viewport.cpp src/window.cpp src/smoke.cpp src/room_tools.cpp src/editors.cpp src/recovery.cpp src/glb.cpp src/light_graph.cpp src/light_bridge.cpp src/panels.cpp
    src/document.hpp src/plan.hpp src/viewport.hpp src/window.hpp src/view_mode.hpp src/drafting.hpp
)
target_link_libraries(kriv-qt PRIVATE Qt6::Widgets Qt6::OpenGLWidgets Qt6::OpenGL Qt6::Test Qt6::Svg)
target_compile_definitions(kriv-qt PRIVATE KRIV_VERSION="${KRIV_VERSION}" KRIV_REVISION="${KRIV_REVISION}")
target_compile_options(kriv-qt PRIVATE -Wall -Wextra -Wpedantic)
qt_add_resources(kriv-qt "defaults" PREFIX "/" BASE ".." FILES
    ../assets/demo.kriv ../assets/branding/kriv-mark.svg ../assets/furniture-cm.glb
    ../assets/icons/sofa.svg ../assets/icons/table.svg ../assets/icons/chair.svg ../assets/icons/bed.svg
    ../assets/icons/shelf.svg ../assets/icons/lamp.svg ../assets/icons/plant.svg ../assets/icons/rug.svg
    ../assets/icons/desk.svg ../assets/icons/cabinet.svg ../assets/icons/side_table.svg
    ../assets/icons/stool.svg ../assets/icons/books.svg ../assets/icons/vase.svg
    ../assets/icons/radio.svg ../assets/icons/picture.svg ../assets/icons/block.svg
)
qt_add_resources(kriv-qt "blender-editor" PREFIX "/assets" BASE "tools" FILES tools/edit_light_in_blender.py)
qt_add_resources(kriv-qt "catalog-geometry" PREFIX "/" BASE "." FILES assets/catalog.mesh)
install(TARGETS kriv-qt RUNTIME DESTINATION .)
install(PROGRAMS run.sh DESTINATION .)
install(FILES README.md ../LICENSE DESTINATION .)
install(FILES ../licenses/CADCraft-MIT.txt DESTINATION licenses)
install(FILES ../assets/demo.kriv DESTINATION . RENAME living-room.kriv)
install(FILES kriv.desktop ../assets/branding/kriv-mark.svg DESTINATION .)
install(FILES tools/edit_light_in_blender.py ../tools/render_in_blender.py DESTINATION tools)
install(FILES examples/measured-room.kriv examples/light-graph-room.kriv DESTINATION .)
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/REVISION.txt" CONTENT "${KRIV_REVISION}\n")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/BUILD.txt" CONTENT
  "kriv ${KRIV_VERSION}\nRevision ${KRIV_REVISION}\nPlatform ${CMAKE_SYSTEM_NAME} ${CMAKE_SYSTEM_PROCESSOR}\nQt ${Qt6_VERSION}\nCompiler ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}\n")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/REVISION.txt" "${CMAKE_CURRENT_BINARY_DIR}/BUILD.txt" DESTINATION .)
