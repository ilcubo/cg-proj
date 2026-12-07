# Warnings for our own targets only. Third-party code is SYSTEM and never gets these.
#
#   ckmpm_set_warnings(<target>)

option(CKMPM_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

function(ckmpm_set_warnings target)
    if(MSVC)
        set(warnings /W4 /permissive- /utf-8)
        if(CKMPM_WARNINGS_AS_ERRORS)
            list(APPEND warnings /WX)
        endif()
    else()
        set(warnings -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
        if(CKMPM_WARNINGS_AS_ERRORS)
            list(APPEND warnings -Werror)
        endif()
    endif()
    target_compile_options(${target} PRIVATE ${warnings})
endfunction()
