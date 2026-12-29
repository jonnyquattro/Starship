# Keep the pinned engine submodule reproducible without a second unpublished fork.
find_package(Git REQUIRED)
set(_starship_engine_patch "${CMAKE_CURRENT_LIST_DIR}/patches/libultraship-coop-rtx.patch")
set(_starship_engine_dir "${CMAKE_SOURCE_DIR}/libultraship")
execute_process(
    COMMAND "${GIT_EXECUTABLE}" apply --reverse --check "${_starship_engine_patch}"
    WORKING_DIRECTORY "${_starship_engine_dir}"
    RESULT_VARIABLE _starship_patch_applied
    OUTPUT_QUIET ERROR_QUIET)
if(NOT _starship_patch_applied EQUAL 0)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" apply --check "${_starship_engine_patch}"
        WORKING_DIRECTORY "${_starship_engine_dir}"
        RESULT_VARIABLE _starship_patch_ready
        OUTPUT_QUIET ERROR_VARIABLE _starship_patch_error)
    if(NOT _starship_patch_ready EQUAL 0)
        message(FATAL_ERROR "The pinned libultraship engine does not match the co-op/RTX patch. Initialize the pinned submodule or reconcile local engine edits first.\n${_starship_patch_error}")
    endif()
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" apply "${_starship_engine_patch}"
        WORKING_DIRECTORY "${_starship_engine_dir}"
        RESULT_VARIABLE _starship_patch_result
        ERROR_VARIABLE _starship_patch_error)
    if(NOT _starship_patch_result EQUAL 0)
        message(FATAL_ERROR "Could not apply the co-op/RTX engine patch: ${_starship_patch_error}")
    endif()
    message(STATUS "Applied the pinned libultraship co-op/RTX patch")
endif()
