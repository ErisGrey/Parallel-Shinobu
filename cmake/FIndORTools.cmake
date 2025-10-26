# FindORTools.cmake - CMake module to locate OR-Tools
#
# Usage:
#   find_package(ORTools REQUIRED)
#   target_link_libraries(your_target ortools::ortools)

find_path(ORTools_INCLUDE_DIR
  NAMES ortools/linear_solver/linear_solver.h
  PATHS
    ENV ORTOOLS_ROOT
    ${CMAKE_PREFIX_PATH}
    /usr/local/include
    /usr/include
)

find_library(ORTools_LIBRARY
  NAMES ortools
  PATHS
    ENV ORTOOLS_ROOT
    ${CMAKE_PREFIX_PATH}
    /usr/local/lib
    /usr/lib
)

include(FindPackageHandleStandardArgs)

find_package_handle_standard_args(ORTools
  REQUIRED_VARS ORTools_INCLUDE_DIR ORTools_LIBRARY
  VERSION_VAR ORTOOLS_VERSION
)

if(ORTools_FOUND)
  add_library(ortools::ortools UNKNOWN IMPORTED)
  set_target_properties(ortools::ortools PROPERTIES
    IMPORTED_LOCATION "${ORTools_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${ORTools_INCLUDE_DIR}"
  )
endif()
