include_guard(DIRECTORY)

# S3-compatible recording sync. The store, signer, and index have no Qt so they
# can be unit tested and called from the C API without a running OBS instance.
add_library(obs-frontend-cloud-core STATIC)
add_library(OBS::frontend-cloud-core ALIAS obs-frontend-cloud-core)

target_sources(
  obs-frontend-cloud-core
  PRIVATE utility/cloud/CloudStore.cpp utility/cloud/fx_cloud.cpp
  PUBLIC utility/cloud/CloudStore.hpp utility/cloud/fx_cloud.h
)

target_include_directories(obs-frontend-cloud-core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(obs-frontend-cloud-core PUBLIC CURL::libcurl)
set_target_properties(obs-frontend-cloud-core PROPERTIES FOLDER frontend POSITION_INDEPENDENT_CODE ON)

target_link_libraries(obs-studio PRIVATE OBS::frontend-cloud-core)
target_sources(
  obs-studio
  PRIVATE
    dialogs/CloudSyncDialog.cpp
    dialogs/CloudSyncDialog.hpp
    utility/cloud/CloudUploader.cpp
    utility/cloud/CloudUploader.hpp
)
