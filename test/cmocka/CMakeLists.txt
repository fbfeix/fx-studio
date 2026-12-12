project(obs-cmocka)

find_package(CMocka CONFIG REQUIRED)

# Serializer test
add_executable(test_serializer test_serializer.c)
target_include_directories(test_serializer PRIVATE ${CMOCKA_INCLUDE_DIR})
target_link_libraries(test_serializer PRIVATE OBS::libobs ${CMOCKA_LIBRARIES})
add_test(test_serializer ${CMAKE_CURRENT_BINARY_DIR}/test_serializer)

# darray test
add_executable(test_darray test_darray.c)
target_include_directories(test_darray PRIVATE ${CMOCKA_INCLUDE_DIR})
target_link_libraries(test_darray PRIVATE OBS::libobs ${CMOCKA_LIBRARIES})

add_test(test_darray ${CMAKE_CURRENT_BINARY_DIR}/test_darray)

# bitstream test
add_executable(test_bitstream test_bitstream.c)
target_include_directories(test_bitstream PRIVATE ${CMOCKA_INCLUDE_DIR})
target_link_libraries(test_bitstream PRIVATE OBS::libobs ${CMOCKA_LIBRARIES})

add_test(test_bitstream ${CMAKE_CURRENT_BINARY_DIR}/test_bitstream)

# OS path test
add_executable(test_os_path test_os_path.c)
target_include_directories(test_os_path PRIVATE ${CMOCKA_INCLUDE_DIR})
target_link_libraries(test_os_path PRIVATE OBS::libobs ${CMOCKA_LIBRARIES})

add_test(test_os_path ${CMAKE_CURRENT_BINARY_DIR}/test_os_path)

# Vertical canvas model test
add_executable(test_vertical_model test_vertical_model.cpp)
target_include_directories(test_vertical_model PRIVATE ${CMOCKA_INCLUDE_DIR})
target_link_libraries(test_vertical_model PRIVATE OBS::frontend-vertical-core ${CMOCKA_LIBRARIES})

add_test(test_vertical_model ${CMAKE_CURRENT_BINARY_DIR}/test_vertical_model)

# Cloud store test
add_executable(test_cloud_store test_cloud_store.cpp)
target_include_directories(test_cloud_store PRIVATE ${CMOCKA_INCLUDE_DIR})
target_link_libraries(test_cloud_store PRIVATE OBS::frontend-cloud-core ${CMOCKA_LIBRARIES})

add_test(test_cloud_store ${CMAKE_CURRENT_BINARY_DIR}/test_cloud_store)
