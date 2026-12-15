include(FetchContent)

set(FETCHCONTENT_UPDATES_DISCONNECTED ON)

# 1. JUCE 8.0.6
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.6
    GIT_SHALLOW    TRUE
)

# 2. nlohmann_json v3.11.3
set(JSON_BuildTests OFF CACHE INTERNAL "")
set(JSON_Install OFF CACHE INTERNAL "")
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.11.3
    GIT_SHALLOW    TRUE
)

# 3. Signalsmith Stretch (automatically fetches signalsmith-linear)
FetchContent_Declare(
    signalsmith_stretch
    GIT_REPOSITORY https://github.com/signalsmith-audio/signalsmith-stretch.git
    GIT_TAG        main
    GIT_SHALLOW    TRUE
)

# 4. CLAP C ABI headers (cross-platform plugin hosting)
FetchContent_Declare(
    clap
    GIT_REPOSITORY https://github.com/free-audio/clap.git
    GIT_TAG        1.2.2
    GIT_SHALLOW    TRUE
)

FetchContent_MakeAvailable(JUCE nlohmann_json signalsmith_stretch clap)

if(NOT TARGET signalsmith_stretch_lib)
    add_library(signalsmith_stretch_lib INTERFACE)
    target_link_libraries(signalsmith_stretch_lib INTERFACE signalsmith-stretch)
    target_include_directories(signalsmith_stretch_lib INTERFACE
        "${signalsmith_stretch_SOURCE_DIR}"
    )
endif()

if(NOT TARGET clap_headers)
    add_library(clap_headers INTERFACE)
    target_include_directories(clap_headers INTERFACE
        "${clap_SOURCE_DIR}/include"
    )
endif()
