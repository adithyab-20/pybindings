# Dynamic Ninja Graph Library - CMake Configuration

set(NINJA_SOURCES
    # Core graph and state management
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/state.cc"           # Global ninja state
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/eval_env.cc"        # Rule binding environment
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/graph.cc"           # Node/Edge structures
    
    # Build system
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/build.cc"           # Builder implementation
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/disk_interface.cc"  # RealDiskInterface
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/status_printer.cc"  # Status::factory
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/real_command_runner.cc" # CommandRunner::factory
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/graphviz.cc"        # GraphViz visualization
    
    # Utility and support functions
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/util.cc"            # General utilities
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/string_piece_util.cc" # String handling
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/edit_distance.cc"   # Error suggestions
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/line_printer.cc"    # Terminal output
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/elide_middle.cc"    # ElideMiddleInPlace
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/subprocess-posix.cc" # CommandRunner
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/clparser.cc"        # CLParser
    
    # Build system integration
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/metrics.cc"         # Performance tracking
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/build_log.cc"       # Build history
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/deps_log.cc"        # Dependency tracking
    
    # Dynamic dependency
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/dyndep.cc"          # Dynamic dependencies
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/dyndep_parser.cc"   # Dyndep file parsing
    
    # Parsing
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/parser.cc"          # Base parser
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/manifest_parser.cc" # Manifest parser
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/version.cc"         # Version handling
    "${CMAKE_SOURCE_DIR}/deps/ninja/src/debug_flags.cc"     # Global debug flags
    
  
)


# Ninja Generated Files Handling

# Ninja uses re2c to generate lexer and parser files from templates.
# We prefer generated files when re2c 2+ is available, otherwise fall back
# to pre-generated versions included in the ninja repository.

find_program(RE2C re2c)
if(RE2C)
    execute_process(COMMAND "${RE2C}" --vernum OUTPUT_VARIABLE RE2C_RAW_VERSION)
    math(EXPR RE2C_MAJOR_VERSION "${RE2C_RAW_VERSION} / 10000")
else()
    set(RE2C_MAJOR_VERSION 0)
endif()

if(${RE2C_MAJOR_VERSION} GREATER 1)
    # Generate lexer and parser files with re2c for optimal performance
    add_custom_command(
        OUTPUT ${CMAKE_BINARY_DIR}/depfile_parser.cc
        COMMAND ${RE2C} -b -i --no-generation-date --no-version 
                -o ${CMAKE_BINARY_DIR}/depfile_parser.cc 
                ${CMAKE_SOURCE_DIR}/deps/ninja/src/depfile_parser.in.cc
        DEPENDS ${CMAKE_SOURCE_DIR}/deps/ninja/src/depfile_parser.in.cc
        COMMENT "Generating depfile_parser.cc with re2c"
    )
    add_custom_command(
        OUTPUT ${CMAKE_BINARY_DIR}/lexer.cc
        COMMAND ${RE2C} -b -i --no-generation-date --no-version 
                -o ${CMAKE_BINARY_DIR}/lexer.cc 
                ${CMAKE_SOURCE_DIR}/deps/ninja/src/lexer.in.cc
        DEPENDS ${CMAKE_SOURCE_DIR}/deps/ninja/src/lexer.in.cc
        COMMENT "Generating lexer.cc with re2c"
    )
    list(APPEND NINJA_SOURCES ${CMAKE_BINARY_DIR}/depfile_parser.cc ${CMAKE_BINARY_DIR}/lexer.cc)
else()
    # Fall back to pre-generated files (may be slightly less optimal)
    message(WARNING "re2c 2+ not found; using pre-generated files")
    list(APPEND NINJA_SOURCES 
        ${CMAKE_SOURCE_DIR}/deps/ninja/src/depfile_parser.cc
        ${CMAKE_SOURCE_DIR}/deps/ninja/src/lexer.cc
    )
endif()


# Ninja Static Library

add_library(ninja_lib STATIC ${NINJA_SOURCES})

# Expose ninja headers to consumers of this library
target_include_directories(ninja_lib PUBLIC ${CMAKE_SOURCE_DIR}/deps/ninja/src)

# Set library properties for professional builds
set_target_properties(ninja_lib PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON  # Required for shared library linking
)


# DyGraph C++ Library  
# Create the main DyGraph library that provides the clean C++ API

add_library(dy_ninja_graph DyGraph.cpp)

target_include_directories(dy_ninja_graph
    PUBLIC 
        # When building: use source directory
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        # When installed: use install prefix
        $<INSTALL_INTERFACE:include>
    PRIVATE 
        # Access to ninja headers for implementation
        ${CMAKE_SOURCE_DIR}/deps/ninja/src
)

# Link against our minimal ninja library
target_link_libraries(dy_ninja_graph PRIVATE ninja_lib)

# Set C++ standard and properties
set_target_properties(dy_ninja_graph PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    VERSION 1.0.0
    SOVERSION 1
)


# Python Bindings

# This creates a Python module that exposes the DyGraph C++ API to Python.

find_package(Python COMPONENTS Interpreter Development QUIET)
if(Python_FOUND)
    find_package(nanobind CONFIG QUIET)
    if(nanobind_FOUND)
        # Create Python extension module
        nanobind_add_module(_core py_bindings.cpp)
        
        # Link against our C++ library
        target_link_libraries(_core PRIVATE dy_ninja_graph)
        
        # Configure installation for scikit-build-core
        install(TARGETS _core 
                LIBRARY DESTINATION dygraph
                COMPONENT python)
        message(STATUS "Python bindings enabled - module: _core")
    else()
        message(STATUS "nanobind not found - Python bindings disabled")
    endif()
else()
    message(STATUS "Python not found - Python bindings disabled")
endif()


# Unit Tests 

find_package(GTest CONFIG QUIET)
if(GTest_FOUND)
    # Create test executable with all test files
    add_executable(test_dy_ninja_graph 
        tests/test_dy_graph.cpp
        tests/test_build_execution.cpp
        tests/test_graph_visualization.cpp
        tests/test_persistence.cpp
    )
    
    # Link against our library and GoogleTest
    target_link_libraries(test_dy_ninja_graph PRIVATE 
        dy_ninja_graph 
        GTest::gtest 
        GTest::gtest_main
    )
    
    # Set test properties
    set_target_properties(test_dy_ninja_graph PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
    )
    
    # Enable explosion
    include(GoogleTest)
    gtest_discover_tests(test_dy_ninja_graph)
    
    message(STATUS "Unit tests enabled - executable: test_dy_ninja_graph")
else()
    message(STATUS "GoogleTest not found - unit tests disabled")
endif()