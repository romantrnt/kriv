cmake_minimum_required(VERSION 3.21)
project(kriv-qt LANGUAGES CXX)
set(KRIV_VERSION "0.8.0")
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
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets OpenGLWidgets OpenGL Test Svg LinguistTools Network)
qt_standard_project_setup()
add_subdirectory(third_party/krita_triangle)
add_subdirectory(third_party/krita_popup)

# Link only the B-rep, tessellation and exchange libraries used by the editor.
find_path(KRIV_OCCT_INCLUDE Standard_Version.hxx PATH_SUFFIXES opencascade REQUIRED)
set(KRIV_OCCT_MODULES TKernel TKMath TKG2d TKG3d TKGeomBase TKBRep TKTopAlgo TKPrim TKBO TKMesh TKXSBase)
find_library(KRIV_OCCT_STEP NAMES TKDESTEP TKSTEP REQUIRED)
set(KRIV_OCCT_LIBRARIES "${KRIV_OCCT_STEP}")
foreach(module IN LISTS KRIV_OCCT_MODULES)
    find_library(KRIV_OCCT_${module} NAMES ${module} REQUIRED)
    list(APPEND KRIV_OCCT_LIBRARIES "${KRIV_OCCT_${module}}")
endforeach()
file(STRINGS "${KRIV_OCCT_INCLUDE}/Standard_Version.hxx" KRIV_OCCT_VERSION_LINE REGEX "^#define +OCC_VERSION_COMPLETE ")
string(REGEX MATCH "[0-9]+[.][0-9]+[.][0-9]+" KRIV_OCCT_VERSION "${KRIV_OCCT_VERSION_LINE}")

find_package(OpenColorIO CONFIG REQUIRED)
find_package(OpenImageIO CONFIG REQUIRED)
find_package(Threads REQUIRED)
function(kriv_add_qtnodes)
    set(BUILD_TESTING OFF)
    set(BUILD_EXAMPLES OFF)
    set(BUILD_DOCS OFF)
    set(BUILD_SHARED_LIBS OFF)
    set(QT_NODES_DEVELOPER_DEFAULTS OFF)
    add_subdirectory(third_party/qtnodes EXCLUDE_FROM_ALL)
endfunction()
kriv_add_qtnodes()

add_subdirectory(third_party/planegcs)
file(STRINGS "${PLANGCS_BOOST_INCLUDE}/boost/version.hpp" KRIV_BOOST_DEFINE REGEX "^#define BOOST_LIB_VERSION ")
string(REGEX MATCH "[0-9]+_[0-9]+" KRIV_BOOST_VERSION "${KRIV_BOOST_DEFINE}")
string(REPLACE "_" "." KRIV_BOOST_VERSION "${KRIV_BOOST_VERSION}")

# Build unmodified pinned CADCraft crates behind the small Qt C ABI adapter.
find_program(KRIV_CARGO cargo REQUIRED)
set(KRIV_CADCRAFT_TARGET "${CMAKE_CURRENT_BINARY_DIR}/cadcraft-target")
set(KRIV_CADCRAFT_PREBUILT "" CACHE FILEPATH "Optional compatible prebuilt CADCraft C ABI library")
set(KRIV_CADCRAFT_LIBRARY "${KRIV_CADCRAFT_TARGET}/release/${CMAKE_STATIC_LIBRARY_PREFIX}kriv_cadcraft${CMAKE_STATIC_LIBRARY_SUFFIX}")
if(NOT KRIV_CADCRAFT_PREBUILT)
add_custom_command(OUTPUT "${KRIV_CADCRAFT_LIBRARY}"
    COMMAND ${CMAKE_COMMAND} -E env "CARGO_TARGET_DIR=${KRIV_CADCRAFT_TARGET}"
        "${KRIV_CARGO}" build --manifest-path "${CMAKE_CURRENT_SOURCE_DIR}/cadcraft/Cargo.toml"
        --locked --release --jobs 2
    DEPENDS cadcraft/Cargo.toml cadcraft/Cargo.lock cadcraft/src/lib.rs
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Building pinned upstream CADCraft engine" VERBATIM)
add_custom_target(kriv-cadcraft-build DEPENDS "${KRIV_CADCRAFT_LIBRARY}")
else()
    set(KRIV_CADCRAFT_LIBRARY "${KRIV_CADCRAFT_PREBUILT}")
endif()
add_library(kriv-cadcraft STATIC IMPORTED)
set_target_properties(kriv-cadcraft PROPERTIES IMPORTED_LOCATION "${KRIV_CADCRAFT_LIBRARY}")
if(MINGW)
    # Rust staticlib native dependencies are not encoded in its archive.
    target_link_libraries(kriv-cadcraft INTERFACE ws2_32 userenv bcrypt ntdll advapi32)
endif()
if(NOT KRIV_CADCRAFT_PREBUILT)
    add_dependencies(kriv-cadcraft kriv-cadcraft-build)
endif()

qt_add_executable(kriv-qt
    src/library_model.cpp src/library_model.hpp
    src/library_preview.cpp src/library_preview.hpp src/library_studio.cpp src/library_studio.hpp
    src/update_service.cpp src/update_service.hpp src/update_install.cpp src/update_install.hpp
    src/viewport_smoke.cpp src/viewport_smoke.hpp src/view_navigation.cpp src/view_navigation.hpp src/photo_smoke.cpp src/photo_smoke.hpp src/user_settings.cpp src/preferences_dialog.cpp src/preferences_smoke.cpp src/workspace_release_smoke.cpp src/workspace_smoke.cpp src/workspace_ui.cpp src/ui_preferences.cpp src/ui_preferences.hpp src/ui_icons.cpp src/ui_icons.hpp src/ui_smoke.cpp src/ui_smoke.hpp
    src/area_zones.cpp src/document_area_zones.cpp src/area_zones_smoke.cpp src/area_zones.hpp
    src/wall_layers.cpp src/document_layers.cpp src/wall_layers_ui.cpp src/wall_layers_smoke.cpp
    src/wall_layers.hpp src/wall_layers_ui.hpp src/wall_layers_smoke.hpp
    src/datums.cpp src/document_datums.cpp src/datums_ui.cpp src/datums_smoke.cpp
    src/datums.hpp src/datums_ui.hpp src/datums_smoke.hpp
    src/wall_paint.cpp src/wall_paint_smoke.cpp
    src/cycles_scene.cpp src/render_smoke.cpp src/final_render.cpp src/render_colour.cpp src/render_colour.hpp src/final_render.hpp src/main.cpp src/document.cpp src/plan.cpp src/viewport.cpp src/window.cpp src/smoke.cpp src/room_tools.cpp src/editors.cpp src/recovery.cpp src/glb.cpp src/floor_material.cpp src/light_graph.cpp src/light_bridge.cpp src/panels.cpp src/cad.cpp src/cad_ui.cpp src/cad_smoke.cpp src/sketch.cpp src/sketch_ui.cpp src/sketch_smoke.cpp
    src/cadcraft.cpp src/cadcraft_document.cpp src/cadcraft_ui.cpp src/cadcraft_smoke.cpp
    src/object_graph.cpp src/object_graph.hpp src/document_object_graph.cpp src/object_graph_editor.cpp src/object_graph_editor.hpp src/object_graph_smoke.cpp
    src/light_graph_editor.cpp src/light_graph_editor.hpp src/light_graph_visual.cpp src/light_graph_visual.hpp src/light_graph_smoke.cpp
    src/document.hpp src/plan.hpp src/viewport.hpp src/window.hpp src/view_mode.hpp src/drafting.hpp src/cad.hpp
)
qt_add_translations(kriv-qt TS_FILES i18n/kriv_en.ts i18n/kriv_ru.ts RESOURCE_PREFIX "/i18n")
qt_add_resources(kriv-qt "interface-style" PREFIX "/interface" BASE "src" FILES src/graphite.qss src/dropdowns.qss)

target_include_directories(kriv-qt SYSTEM PRIVATE "${KRIV_OCCT_INCLUDE}")
target_include_directories(kriv-qt PRIVATE third_party/planegcs)
set_target_properties(kriv-qt PROPERTIES INSTALL_RPATH "$ORIGIN/lib")
target_link_libraries(kriv-qt PRIVATE OpenColorIO::OpenColorIO OpenImageIO::OpenImageIO QtNodes::QtNodes kriv-planegcs kriv_krita_triangle kriv_krita_popup kriv-cadcraft ${CMAKE_DL_LIBS} Threads::Threads ${KRIV_OCCT_LIBRARIES} Qt6::Widgets Qt6::OpenGLWidgets Qt6::OpenGL Qt6::Test Qt6::Svg Qt6::Network)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Qt6 6.4 REQUIRED COMPONENTS DBus)
    target_link_libraries(kriv-qt PRIVATE Qt6::DBus)
endif()
set_property(SOURCE src/main.cpp src/light_graph_smoke.cpp src/object_graph_smoke.cpp APPEND PROPERTY COMPILE_DEFINITIONS KRIV_VERSION="${KRIV_VERSION}" KRIV_REVISION="${KRIV_REVISION}")
if(MSVC)
    target_compile_options(kriv-qt PRIVATE /W4 /utf-8)
else()
    target_compile_options(kriv-qt PRIVATE -Wall -Wextra -Wpedantic)
endif()
qt_add_resources(kriv-qt "defaults" PREFIX "/" BASE ".." FILES
    ../assets/icons/krita/dark_krita_tool_freehand.svg
    ../assets/icons/krita/dark_krita_tool_color_fill.svg
    ../assets/icons/krita/light_krita_tool_freehand.svg
    ../assets/icons/krita/light_krita_tool_color_fill.svg
    ../assets/icons/krita/light_config-popup-palette.svg
    ../assets/icons/krita/dark_config-popup-palette.svg
    ../assets/icons/krita/wall-0.png
    ../assets/icons/krita/wall-1.png
    ../assets/icons/krita/wall-2.png
    ../assets/icons/krita/wall-3.png
    ../assets/icons/krita/wall-4.png
    ../assets/demo.kriv ../assets/branding/anomalous-move.jpg ../assets/branding/kriv-mark.svg ../assets/furniture-cm.glb
    ../assets/icons/sofa.svg ../assets/icons/table.svg ../assets/icons/chair.svg ../assets/icons/bed.svg
    ../assets/icons/shelf.svg ../assets/icons/lamp.svg ../assets/icons/plant.svg ../assets/icons/rug.svg
    ../assets/icons/desk.svg ../assets/icons/cabinet.svg ../assets/icons/side_table.svg
    ../assets/icons/stool.svg ../assets/icons/books.svg ../assets/icons/vase.svg
    ../assets/icons/radio.svg ../assets/icons/picture.svg ../assets/icons/block.svg
    ../assets/icons/tabler/adjustments-horizontal.svg
    ../assets/icons/tabler/archive.svg
    ../assets/icons/tabler/armchair.svg
    ../assets/icons/tabler/arrow-back-up.svg
    ../assets/icons/tabler/arrow-forward-up.svg
    ../assets/icons/tabler/arrows-move.svg
    ../assets/icons/tabler/axis-x.svg
    ../assets/icons/tabler/bed.svg
    ../assets/icons/tabler/books.svg
    ../assets/icons/tabler/bottle.svg
    ../assets/icons/tabler/box-align-bottom.svg
    ../assets/icons/tabler/bulb.svg
    ../assets/icons/tabler/camera.svg
    ../assets/icons/tabler/camera-off.svg
    ../assets/icons/tabler/camera-plus.svg
    ../assets/icons/tabler/circle.svg
    ../assets/icons/tabler/circle-dotted.svg
    ../assets/icons/tabler/cube.svg
    ../assets/icons/tabler/cube-3d-sphere.svg
    ../assets/icons/tabler/cube-plus.svg
    ../assets/icons/tabler/cut.svg
    ../assets/icons/tabler/desk.svg
    ../assets/icons/tabler/device-floppy.svg
    ../assets/icons/tabler/dimensions.svg
    ../assets/icons/tabler/door.svg
    ../assets/icons/tabler/door-enter.svg
    ../assets/icons/tabler/door-exit.svg
    ../assets/icons/tabler/eye.svg
    ../assets/icons/tabler/file-3d.svg
    ../assets/icons/tabler/file-export.svg
    ../assets/icons/tabler/file-import.svg
    ../assets/icons/tabler/file-pencil.svg
    ../assets/icons/tabler/file-plus.svg
    ../assets/icons/tabler/filter.svg
    ../assets/icons/tabler/focus-2.svg
    ../assets/icons/tabler/folder-open.svg
    ../assets/icons/tabler/folders.svg
    ../assets/icons/tabler/grid-4x4.svg
    ../assets/icons/tabler/hand-stop.svg
    ../assets/icons/tabler/hierarchy-2.svg
    ../assets/icons/tabler/history.svg
    ../assets/icons/tabler/keyboard.svg
    ../assets/icons/tabler/lamp.svg
    ../assets/icons/tabler/layout-dashboard.svg
    ../assets/icons/tabler/layout-grid.svg
    ../assets/icons/tabler/layout-sidebar.svg
    ../assets/icons/tabler/line.svg
    ../assets/icons/tabler/list-tree.svg
    ../assets/icons/tabler/palette.svg
    ../assets/icons/tabler/pencil.svg
    ../assets/icons/tabler/photo.svg
    ../assets/icons/tabler/plant.svg
    ../assets/icons/tabler/pointer.svg
    ../assets/icons/tabler/radio.svg
    ../assets/icons/tabler/rectangle.svg
    ../assets/icons/tabler/rotate-3d.svg
    ../assets/icons/tabler/ruler-measure.svg
    ../assets/icons/tabler/search.svg
    ../assets/icons/tabler/settings.svg
    ../assets/icons/tabler/sofa.svg
    ../assets/icons/tabler/sphere.svg
    ../assets/icons/tabler/stack-2.svg
    ../assets/icons/tabler/sun.svg
    ../assets/icons/tabler/chevron-down.svg
    ../assets/icons/tabler/chevron-up.svg
    ../assets/icons/tabler/graphite-chevron-down.svg
    ../assets/icons/tabler/graphite-chevron-up.svg
    ../assets/icons/tabler/muted-chevron-down.svg
    ../assets/icons/tabler/muted-chevron-up.svg
    ../assets/icons/tabler/transform.svg
    ../assets/icons/tabler/trash.svg
    ../assets/icons/tabler/vector-spline.svg
    ../assets/icons/tabler/walk.svg
    ../assets/icons/tabler/wall.svg
    ../assets/icons/tabler/window.svg
    ../assets/icons/tabler/zoom-scan.svg
    ../assets/icons/tabler/polygon.svg ../assets/icons/tabler/box.svg ../assets/icons/tabler/circle-dot.svg
)
qt_add_resources(kriv-qt "check-icon" PREFIX "/assets" BASE "assets" FILES assets/check-small.svg)
qt_add_resources(kriv-qt "texture-fixture" PREFIX "/assets" BASE "examples" FILES examples/woven-chair.glb)
qt_add_resources(kriv-qt "catalog-geometry" PREFIX "/" BASE "." FILES assets/catalog.mesh)
install(TARGETS kriv-qt RUNTIME DESTINATION .)
if(NOT WIN32)
    install(PROGRAMS run.sh DESTINATION .)
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
file(READ README.md KRIV_ARCHIVE_README)
string(REPLACE "../docs/MATERIALS.md" "docs/MATERIALS.md" KRIV_ARCHIVE_README "${KRIV_ARCHIVE_README}")
string(REPLACE "../docs/SKETCH.md" "docs/SKETCH.md" KRIV_ARCHIVE_README "${KRIV_ARCHIVE_README}")
string(REPLACE "../docs/CAD.md" "docs/CAD.md" KRIV_ARCHIVE_README "${KRIV_ARCHIVE_README}")
string(REPLACE "../docs/DATUMS.md" "docs/DATUMS.md" KRIV_ARCHIVE_README "${KRIV_ARCHIVE_README}")
string(REPLACE "../docs/CADCRAFT.md" "docs/CADCRAFT.md" KRIV_ARCHIVE_README "${KRIV_ARCHIVE_README}")
string(REPLACE "../docs/WALL_LAYERS.md" "docs/WALL_LAYERS.md" KRIV_ARCHIVE_README "${KRIV_ARCHIVE_README}")
string(REPLACE "../docs/AREA_ZONES.md" "docs/AREA_ZONES.md" KRIV_ARCHIVE_README "${KRIV_ARCHIVE_README}")
string(REPLACE "../docs/CYCLES_TRANSFER.md" "docs/CYCLES_TRANSFER.md" KRIV_ARCHIVE_README "${KRIV_ARCHIVE_README}")
string(REPLACE "../docs/OBJECT_NODES.md" "docs/OBJECT_NODES.md" KRIV_ARCHIVE_README "${KRIV_ARCHIVE_README}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/README.md" CONTENT "${KRIV_ARCHIVE_README}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/README.md" ../LICENSE ../THIRD_PARTY_NOTICES.md DESTINATION .)
install(FILES ../licenses/CADCraft-MIT.txt ../licenses/Tabler-MIT.txt ../licenses/QtNodes-BSD-3-Clause.txt ../licenses/QtNodes-Lucide-ISC.txt DESTINATION licenses)
install(FILES ../licenses/Tabler-SOURCES.md DESTINATION licenses)
install(DIRECTORY ../licenses/krita-icons/ DESTINATION licenses/krita-icons)
install(DIRECTORY ../assets/icons/krita/ DESTINATION licenses/krita-icons/artwork)
install(DIRECTORY ../licenses/colour/ DESTINATION licenses/colour)
install(DIRECTORY ../licenses/cadcraft/ DESTINATION licenses/cadcraft)
install(FILES cadcraft/Cargo.toml cadcraft/Cargo.lock cadcraft/cadcraft.h DESTINATION sources/cadcraft)
install(FILES cadcraft/src/lib.rs DESTINATION sources/cadcraft/src)
install(FILES ../assets/demo.kriv DESTINATION . RENAME living-room.kriv)
install(FILES kriv.desktop ../assets/branding/kriv-mark.svg DESTINATION .)
install(FILES ../tools/render_in_blender.py DESTINATION tools)
install(FILES examples/woven-chair.glb examples/measured-room.kriv examples/light-graph-room.kriv
    examples/cad-plate.kriv examples/cad-angle.kriv examples/cad-constrained.kriv examples/mixed-constrained.kriv
    examples/cadcraft-curves.kriv DESTINATION .)
install(DIRECTORY third_party/planegcs/ DESTINATION sources/planegcs)
install(FILES third_party/planegcs/COPYING.LIB third_party/planegcs/Eigen-MPL-2.0.txt third_party/planegcs/Boost-1.0.txt DESTINATION licenses/planegcs)
install(FILES ../tools/qa/make_material_chair.py DESTINATION tools)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../docs/MATERIALS.md")
file(READ ../docs/MATERIALS.md KRIV_ARCHIVE_MATERIALS)
string(REPLACE "../tools/qa/make_material_chair.py" "../tools/make_material_chair.py" KRIV_ARCHIVE_MATERIALS "${KRIV_ARCHIVE_MATERIALS}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/MATERIALS.md" CONTENT "${KRIV_ARCHIVE_MATERIALS}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/MATERIALS.md" DESTINATION docs)
install(FILES ../docs/PREFERENCES.md ../docs/INTERFACE.md ../docs/WORKSPACE.md ../docs/SKETCH.md ../docs/CAD.md ../docs/FORMAT.md ../docs/DATUMS.md ../docs/CADCRAFT.md ../docs/WALL_LAYERS.md ../docs/AREA_ZONES.md ../docs/CYCLES_TRANSFER.md ../docs/LIGHTING_NODES.md ../docs/OBJECT_NODES.md ../docs/INTERIOR_RENDER.md ../docs/SHADING_WORKSPACE.md ../docs/releases/0.7.0.md ../docs/releases/0.8.0.md ../docs/INSTALLER_CANDIDATES.md ../docs/UPDATE_CENTER.md DESTINATION docs)
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/REVISION.txt" CONTENT "${KRIV_REVISION}\n")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/BUILD.txt" CONTENT
  "kriv ${KRIV_VERSION}\nRevision ${KRIV_REVISION}\nPlatform ${CMAKE_SYSTEM_NAME} ${CMAKE_SYSTEM_PROCESSOR}\nQt ${Qt6_VERSION}\nOCCT ${KRIV_OCCT_VERSION}\nPlaneGCS FreeCAD 1.1.1 0108fd4b4850cc46e625b60e53cea7a7bbe69f8d\nEigen 3.4.0\nBoost headers ${KRIV_BOOST_VERSION}\nCompiler ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}\n")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/REVISION.txt" "${CMAKE_CURRENT_BINARY_DIR}/BUILD.txt" DESTINATION .)

include(CTest)
if(BUILD_TESTING)
    add_executable(kriv-display-tests src/cycles_display_test.cpp src/cycles_scene.cpp src/light_graph.cpp)
    target_link_libraries(kriv-display-tests PRIVATE Qt6::Gui)
    add_test(NAME cycles-display-transfer COMMAND kriv-display-tests "${CMAKE_CURRENT_BINARY_DIR}/display-test-evidence")
    add_executable(kriv-render-preset-tests ../tests/render-presets/smoke.cpp src/light_graph.cpp)
    target_include_directories(kriv-render-preset-tests PRIVATE src)
    target_link_libraries(kriv-render-preset-tests PRIVATE Qt6::Widgets)
    add_test(NAME render-preset-exchange COMMAND kriv-render-preset-tests)
    set_tests_properties(render-preset-exchange PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME area-zones COMMAND kriv-qt --test-area-zones "${CMAKE_CURRENT_BINARY_DIR}/test-evidence/area-zones")
    set_tests_properties(area-zones PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME wall-layers COMMAND kriv-qt --test-wall-layers "${CMAKE_CURRENT_BINARY_DIR}/test-evidence/wall-layers")
    set_tests_properties(wall-layers PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(kriv-object-graph-tests src/object_graph_test.cpp src/object_graph.cpp)
    target_link_libraries(kriv-object-graph-tests PRIVATE Qt6::Gui)
    add_test(NAME object-graphs COMMAND kriv-object-graph-tests)
    add_executable(kriv-cycles-tests src/cycles_scene_test.cpp src/cycles_scene.cpp src/light_graph.cpp)
    target_link_libraries(kriv-cycles-tests PRIVATE Qt6::Gui)
    target_compile_options(kriv-cycles-tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME standalone-cycles COMMAND kriv-cycles-tests "${CMAKE_CURRENT_BINARY_DIR}/cycles-test-evidence")
    add_test(NAME photo-camera COMMAND kriv-qt --test-photo-camera "${CMAKE_CURRENT_BINARY_DIR}/photo-test-evidence")
    set_tests_properties(photo-camera PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME construction-datums
        COMMAND kriv-qt --test-datums "${CMAKE_CURRENT_BINARY_DIR}/test-evidence/datums")
    set_tests_properties(construction-datums PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME cadcraft-upstream COMMAND ${CMAKE_COMMAND} -E env
        "CARGO_TARGET_DIR=${KRIV_CADCRAFT_TARGET}"
        "${KRIV_CARGO}" test --manifest-path "${CMAKE_CURRENT_SOURCE_DIR}/cadcraft/Cargo.toml"
        --locked --release --jobs 2)
    add_test(NAME cadcraft-native COMMAND kriv-qt --verify-cadcraft
        "${CMAKE_CURRENT_BINARY_DIR}/evidence/cadcraft")
    set_tests_properties(cadcraft-native PROPERTIES TIMEOUT 90
        ENVIRONMENT "QT_QPA_PLATFORM=xcb;QT_LOGGING_RULES=*.info=true;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-user-data")
endif()

option(KRIV_PARENT_MOTION_TEST "Build the portable furniture motion regression" OFF)
if(KRIV_PARENT_MOTION_TEST)
    enable_testing()
    add_executable(kriv-parent-motion-test tests/parent_motion.cpp src/document.cpp src/document.hpp
        src/room_tools.cpp src/cad.cpp src/sketch.cpp src/glb.cpp src/light_graph.cpp
        src/wall_paint.cpp src/datums.cpp src/document_datums.cpp src/cadcraft.cpp src/cadcraft_document.cpp
        src/wall_layers.cpp src/document_layers.cpp src/area_zones.cpp src/document_area_zones.cpp src/user_settings.cpp src/object_graph.cpp src/document_object_graph.cpp)
    set_target_properties(kriv-parent-motion-test PROPERTIES AUTOMOC ON)
    target_include_directories(kriv-parent-motion-test PRIVATE src third_party/planegcs "${KRIV_OCCT_INCLUDE}")
    target_link_libraries(kriv-parent-motion-test PRIVATE kriv-planegcs kriv-cadcraft ${CMAKE_DL_LIBS} Threads::Threads ${KRIV_OCCT_LIBRARIES} Qt6::Widgets Qt6::OpenGL)
    add_test(NAME parent-motion COMMAND kriv-parent-motion-test)
endif()

if(WIN32)
    add_executable(kriv-update-helper WIN32 src/update_helper_win.cpp)
    target_link_libraries(kriv-update-helper PRIVATE bcrypt shell32 wintrust)
    if(MINGW)
        target_link_options(kriv-update-helper PRIVATE -municode -static -static-libgcc -static-libstdc++)
    endif()
    target_link_libraries(kriv-qt PRIVATE wintrust)
    install(TARGETS kriv-update-helper RUNTIME DESTINATION .)
endif()
