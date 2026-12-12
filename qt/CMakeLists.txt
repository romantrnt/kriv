cmake_minimum_required(VERSION 3.21)
project(kriv-qt LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets OpenGLWidgets OpenGL Test Svg)
qt_standard_project_setup()

qt_add_executable(kriv-qt
    src/main.cpp src/document.cpp src/plan.cpp src/viewport.cpp src/window.cpp src/smoke.cpp
    src/document.hpp src/plan.hpp src/viewport.hpp src/window.hpp src/drafting.hpp
)
target_link_libraries(kriv-qt PRIVATE Qt6::Widgets Qt6::OpenGLWidgets Qt6::OpenGL Qt6::Test Qt6::Svg)
target_compile_options(kriv-qt PRIVATE -Wall -Wextra -Wpedantic)
qt_add_resources(kriv-qt "defaults" PREFIX "/" BASE ".." FILES
    ../assets/demo.kriv ../assets/branding/kriv.png
    ../assets/icons/sofa.svg ../assets/icons/table.svg ../assets/icons/chair.svg ../assets/icons/bed.svg
    ../assets/icons/shelf.svg ../assets/icons/lamp.svg ../assets/icons/plant.svg ../assets/icons/rug.svg
    ../assets/icons/desk.svg ../assets/icons/cabinet.svg ../assets/icons/side_table.svg
    ../assets/icons/stool.svg ../assets/icons/books.svg ../assets/icons/vase.svg
    ../assets/icons/radio.svg ../assets/icons/picture.svg ../assets/icons/block.svg
)
qt_add_resources(kriv-qt "catalog-geometry" PREFIX "/" BASE "." FILES assets/catalog.mesh)
install(TARGETS kriv-qt RUNTIME DESTINATION .)
install(PROGRAMS run.sh DESTINATION .)
install(FILES README.md ../LICENSE DESTINATION .)
install(FILES ../licenses/CADCraft-MIT.txt DESTINATION licenses)
install(FILES ../assets/demo.kriv DESTINATION . RENAME living-room.kriv)
