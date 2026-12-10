cmake_minimum_required(VERSION 3.28)

project(droidcam-connect-test LANGUAGES CXX)

set(DROIDCAM_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../../plugins/third-party/droidcam-obs/src")
set(DROIDCAM_PATCH "${CMAKE_CURRENT_SOURCE_DIR}/../../build-aux/patches/droidcam-connect-so-error.patch")
set(PATCHED_NET "${CMAKE_CURRENT_BINARY_DIR}/src/net.cc")

add_custom_command(
  OUTPUT "${PATCHED_NET}"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/src"
  COMMAND "${CMAKE_COMMAND}" -E copy "${DROIDCAM_SRC}/net.cc" "${PATCHED_NET}"
  COMMAND patch -d "${CMAKE_CURRENT_BINARY_DIR}" -p1 --batch -i "${DROIDCAM_PATCH}"
  DEPENDS "${DROIDCAM_SRC}/net.cc" "${DROIDCAM_PATCH}"
  COMMENT "Apply the DroidCam connect fix"
)

add_executable(droidcam_connect_test connect-refused.cpp blog-stub.cpp "${PATCHED_NET}")
target_include_directories(droidcam_connect_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/stub" "${DROIDCAM_SRC}")
target_compile_features(droidcam_connect_test PRIVATE cxx_std_17)

find_package(Threads REQUIRED)
target_link_libraries(droidcam_connect_test PRIVATE Threads::Threads)

enable_testing()
add_test(NAME droidcam_connect_test COMMAND droidcam_connect_test)
