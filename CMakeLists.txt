cmake_minimum_required(VERSION 3.20)
project(tiny_agent_cpp VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# cpp-httplib is used as the embedded HTTP server.
# Offline-friendly flow:
# 1) If third_party/httplib.h exists, use it directly.
# 2) Otherwise try FetchContent from GitHub.
if(EXISTS "${PROJECT_SOURCE_DIR}/third_party/httplib.h")
  add_library(httplib_local INTERFACE)
  target_include_directories(httplib_local INTERFACE "${PROJECT_SOURCE_DIR}/third_party")
  add_library(httplib::httplib ALIAS httplib_local)
else()
  FetchContent_Declare(
    cpp_httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG v0.16.3
  )
  FetchContent_MakeAvailable(cpp_httplib)
endif()

find_package(CURL REQUIRED)
find_package(yaml-cpp REQUIRED)

add_executable(tiny_agent_cpp
  src/main.cpp
  src/memory_store.cpp
  src/skills_loader.cpp
  src/context_builder.cpp
  src/tools.cpp
  src/openai_stream_client.cpp
  src/agent_loop.cpp
  src/tiny_agent.cpp
)

target_include_directories(tiny_agent_cpp PRIVATE
  ${PROJECT_SOURCE_DIR}/include
)

target_link_libraries(tiny_agent_cpp PRIVATE
  httplib::httplib
  CURL::libcurl
  yaml-cpp
)

# nlohmann/json is header-only and available system-wide in this environment.
# If your machine does not have it, install your distro package first.
