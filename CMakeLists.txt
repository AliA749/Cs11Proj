cmake_minimum_required(VERSION 3.21)
project(FillHelper LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network Multimedia MultimediaWidgets)
qt_standard_project_setup()

# Qt window app
qt_add_executable(FillHelper WIN32 gui.cpp core.cpp core.h photo.cpp photo.h)
target_link_libraries(FillHelper PRIVATE Qt6::Widgets Qt6::Network Qt6::Multimedia Qt6::MultimediaWidgets)

# console version (no Qt)
add_executable(FillHelperConsole project.cpp core.cpp core.h)
