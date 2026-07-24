cmake_minimum_required(VERSION 3.15)
project(GumSolver CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_library(gumcore
    src/board.cpp
    src/parser.cpp
    src/game.cpp
    src/render.cpp
    src/solver.cpp
)
target_include_directories(gumcore PUBLIC include)

add_executable(gum src/main.cpp)
target_link_libraries(gum PRIVATE gumcore)
