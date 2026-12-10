cmake_minimum_required(VERSION 3.28)

project(linux-update-test LANGUAGES CXX)

add_executable(
  linux_update_test
  test-linux-update.cpp
  "${CMAKE_CURRENT_SOURCE_DIR}/../../frontend/utility/LinuxUpdate.cpp"
)
target_include_directories(linux_update_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../frontend/utility")
target_compile_features(linux_update_test PRIVATE cxx_std_17)

enable_testing()
add_test(NAME linux_update_test COMMAND linux_update_test)
