# Reject mixed Qt installations (e.g. Homebrew qtbase + Qt online installer)
# at configure time rather than failing later with mismatched QtPrivate symbols.
function(gladmediagen_verify_single_qt_prefix)
    set(options)
    set(oneValueArgs)
    set(multiValueArgs COMPONENTS)
    cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    set(_ref_prefix "")
    foreach(_comp IN LISTS ARG_COMPONENTS)
        if(DEFINED "Qt6${_comp}_DIR")
            get_filename_component(_mod_prefix "${Qt6${_comp}_DIR}/../../.." ABSOLUTE)
            get_filename_component(_mod_prefix "${_mod_prefix}" REALPATH)
            if(NOT _ref_prefix)
                set(_ref_prefix "${_mod_prefix}")
            elseif(NOT "${_mod_prefix}" STREQUAL "${_ref_prefix}")
                message(FATAL_ERROR
                    "Qt6 modules resolved from different installations:\n"
                    "  reference: ${_ref_prefix}\n"
                    "  ${_comp}: ${_mod_prefix}\n"
                    "Set CMAKE_PREFIX_PATH to a single Qt 6.10+ installation.")
            endif()
        endif()
    endforeach()
endfunction()
