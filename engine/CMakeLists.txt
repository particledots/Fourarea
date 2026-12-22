# The Fourarea audio engine. Plain C++17, no JUCE, no plugin code.
# Later plugins can reuse this folder (step matrix, readers, drift, ladder filter, band-limiting, decimator, voices).

add_library(fourarea_engine STATIC
    src/Engine.cpp
    src/Decimator.cpp
)

target_include_directories(fourarea_engine PUBLIC include)
target_compile_features(fourarea_engine PUBLIC cxx_std_17)

if(FOURAREA_BUILD_TESTS)
    add_executable(fourarea_engine_test tests/engine_test.cpp)
    target_link_libraries(fourarea_engine_test PRIVATE fourarea_engine)
    add_test(NAME engine COMMAND fourarea_engine_test)
endif()
