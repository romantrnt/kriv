cmake_minimum_required(VERSION 3.21)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(kriv-krita-popup LANGUAGES CXX)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
    qt_standard_project_setup()
endif()

add_library(kriv_krita_popup SHARED kis_popup_palette.cpp kis_popup_palette.h)
set_target_properties(kriv_krita_popup PROPERTIES
    AUTOMOC ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES)
target_compile_features(kriv_krita_popup PRIVATE cxx_std_20)
target_link_libraries(kriv_krita_popup PUBLIC Qt6::Widgets)
include(GenerateExportHeader)
generate_export_header(kriv_krita_popup)
target_include_directories(kriv_krita_popup PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")

install(TARGETS kriv_krita_popup RUNTIME DESTINATION . LIBRARY DESTINATION lib)
install(FILES LICENSE DESTINATION licenses/krita-popup)
install(FILES kis_popup_palette.cpp kis_popup_palette.h radial_motion.hpp CMakeLists.txt LICENSE NOTICE.md
        DESTINATION sources/krita-popup)
