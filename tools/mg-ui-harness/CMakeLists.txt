# Dafin: offscreen screenshot harness of the Motion Graphics workspace QML (docs/motion-graphics-workspace.md).
# Not part of the app build. Run tools/mg-ui-harness/shoot.sh; it needs Qt 6.4+ (Core, Gui, Qml, Quick,
# QuickControls2) and builds against the real core sources.
cmake_minimum_required(VERSION 3.21)
project(mgharness CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2)
get_filename_component(R "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(S ${R}/src/core/scene)
add_executable(mgharness main.cpp ${S}/MotionGraphics.cpp ${S}/MotionGraphicsTools.cpp ${S}/SceneTitle.cpp ${S}/SceneMotion.cpp
  ${S}/SceneFx.cpp ${S}/SceneFxEdit.cpp ${S}/SceneFxUi.cpp ${S}/SceneMotionEdit.cpp ${S}/SceneMotionUi.cpp ${S}/SceneMotionTools.cpp
  ${S}/SceneMaskKernel.cpp ${S}/SceneMaskEdit.cpp ${S}/SceneMaskUi.cpp ${S}/SceneShapes.cpp ${S}/SceneShapesEdit.cpp ${S}/SceneKeycaps.cpp)
target_include_directories(mgharness PRIVATE ${R}/src ${CMAKE_CURRENT_BINARY_DIR})
target_compile_options(mgharness PRIVATE -ffp-contract=off)
target_link_libraries(mgharness PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)
