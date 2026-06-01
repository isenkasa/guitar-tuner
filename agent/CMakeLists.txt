cmake_minimum_required(VERSION 3.20)

project(guitar_tuner_agent LANGUAGES CXX)

add_executable(tuner-agent
    src/main.cpp
)

target_compile_features(tuner-agent PRIVATE cxx_std_17)
target_include_directories(tuner-agent PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor"
)

if(APPLE)
    target_link_libraries(tuner-agent PRIVATE
        "-framework CoreAudio"
        "-framework AudioToolbox"
        "-framework AudioUnit"
        "-framework CoreFoundation"
    )
elseif(UNIX)
    target_link_libraries(tuner-agent PRIVATE pthread m dl)
endif()
