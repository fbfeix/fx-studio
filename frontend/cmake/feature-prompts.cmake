include_guard(DIRECTORY)

# Clipboard prompts and local take deletion. Neither piece uses Qt or libobs,
# so the unit test can compile them on their own.
add_library(obs-frontend-prompt-core STATIC)
add_library(OBS::frontend-prompt-core ALIAS obs-frontend-prompt-core)

target_sources(
  obs-frontend-prompt-core
  PRIVATE utility/prompts/PromptCopy.cpp utility/recordings/RecordingFiles.cpp
  PUBLIC utility/prompts/PromptCopy.hpp utility/recordings/RecordingFiles.hpp
)

target_include_directories(obs-frontend-prompt-core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
set_target_properties(obs-frontend-prompt-core PROPERTIES FOLDER frontend POSITION_INDEPENDENT_CODE ON)

target_link_libraries(obs-studio PRIVATE OBS::frontend-prompt-core)
target_sources(obs-studio PRIVATE dialogs/PromptCopiesPage.cpp dialogs/PromptCopiesPage.hpp)
