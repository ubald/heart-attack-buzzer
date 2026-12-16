cmake_minimum_required(VERSION 3.16)

# Set by the flake's dev shell (see flake.nix); there is no vendored copy in the repository.
if(NOT DEFINED ENV{HOMEKIT_PATH})
  message(FATAL_ERROR "HOMEKIT_PATH is not set. Enter the dev shell with direnv (use flake) or run `nix develop`.")
endif()
set(HOMEKIT_PATH $ENV{HOMEKIT_PATH})

# sdkconfig.local holds the Wi-Fi and broker secrets; it is ignored by git and optional.
set(SDKCONFIG_DEFAULTS "sdkconfig.defaults")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.local")
  list(APPEND SDKCONFIG_DEFAULTS "sdkconfig.local")
endif()

set(EXTRA_COMPONENT_DIRS
    ${HOMEKIT_PATH}/components
    ${HOMEKIT_PATH}/components/homekit
    ${HOMEKIT_PATH}/examples/common
)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(heart-attack-buzzer)
