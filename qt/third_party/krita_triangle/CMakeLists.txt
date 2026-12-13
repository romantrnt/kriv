cmake_minimum_required(VERSION 3.21)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(kriv-krita-triangle LANGUAGES CXX)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
    qt_standard_project_setup()
endif()

add_library(kriv_krita_triangle SHARED KoTriangleColorSelector.cpp KoTriangleColorSelector.h)
set_target_properties(kriv_krita_triangle PROPERTIES
    AUTOMOC ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES)
target_compile_features(kriv_krita_triangle PRIVATE cxx_std_20)
target_link_libraries(kriv_krita_triangle PUBLIC Qt6::Widgets)
include(GenerateExportHeader)
generate_export_header(kriv_krita_triangle)
target_include_directories(kriv_krita_triangle PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")

install(TARGETS kriv_krita_triangle RUNTIME DESTINATION . LIBRARY DESTINATION lib)
install(FILES LICENSE DESTINATION licenses/krita-triangle)
install(FILES KoTriangleColorSelector.cpp KoTriangleColorSelector.h CMakeLists.txt LICENSE NOTICE.md
        DESTINATION sources/krita-triangle)
