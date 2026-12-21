cmake_minimum_required(VERSION 3.16)
project(ndstrim LANGUAGES CXX)

add_executable(ndstrim src/ndstrim.cpp)
target_compile_features(ndstrim PRIVATE cxx_std_17)
set_target_properties(ndstrim PROPERTIES CXX_EXTENSIONS OFF)
if(MINGW)
    target_link_options(ndstrim PRIVATE -municode)
endif()

include(GNUInstallDirs)
install(TARGETS ndstrim RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 3.6 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME cli COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli.py" "$<TARGET_FILE:ndstrim>")
    endif()
endif()
