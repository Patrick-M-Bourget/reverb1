# The DSP Engine: plain C++. It includes and links nothing of JUCE's (tests/CMakeLists.txt checks it).
add_compile_options(${reverb1_compile_options})
add_library(reverb1_engine STATIC
    src/Engine.cpp
    src/Settings.cpp
)
add_library(reverb1::engine ALIAS reverb1_engine)

target_include_directories(reverb1_engine PUBLIC include PRIVATE src)
target_compile_features(reverb1_engine PUBLIC cxx_std_20)
# plugkit's shared Engine pieces: the Smoother, the run grid, subnormal flushing, the settings hand-off and the
# units. Public, as a plugin's Engine headers usually read plugkit's types.
target_link_libraries(reverb1_engine PUBLIC plugkit::dsp)

if(MSVC)
    target_compile_options(reverb1_engine PRIVATE /W4)
else()
    target_compile_options(reverb1_engine PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
endif()
# Linked into the plugin formats that load as shared libraries (VST3, CLAP), so built position-independent.
set_target_properties(reverb1_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
