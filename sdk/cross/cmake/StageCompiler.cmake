# Assemble a developer-local first-launch toolchain. Runtime dependencies of
# the compiler remain system requirements for this developer build.
function(xber_stage_compiler target config)
    find_program(xber_clang NAMES clang REQUIRED)
    if(WIN32)
        find_program(xber_linker NAMES lld-link REQUIRED)
    else()
        find_program(xber_linker NAMES ld.lld REQUIRED)
    endif()
    get_filename_component(config_dir "${config}" DIRECTORY)
    set(dest "$<TARGET_FILE_DIR:${target}>/compiler")
    set(metadata "${CMAKE_CURRENT_BINARY_DIR}/${target}_metadata")
    set(platform_commands)
    if(WIN32)
        set(support "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/${target}_support")
        list(APPEND platform_commands
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${support}" "${dest}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${XBE_SDK_DIR}/runtime/app/portable_guest_crt.cc" "${dest}/")
    endif()
    add_custom_target("${target}_compiler" ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory "${dest}/config" "${dest}/include/app"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${config_dir}" "${dest}/config"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:xbe_recomp>"
            "${xber_clang}" "${xber_linker}"
            "${XBE_SDK_DIR}/runtime/app/portable_guest_module.cc"
            "${metadata}/insn_hooks.inc" "${dest}/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${XBE_SDK_DIR}/runtime/app/portable_guest_abi.h" "${dest}/include/app/"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${XBE_XDK_DIR}" "${dest}/xdk"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${XBE_SDK_DIR}/runtime/cpu/freestanding" "${dest}/freestanding"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${XBE_SDK_DIR}/runtime/cpu" "${dest}/include/cpu"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${XBE_SDK_DIR}/runtime/audio" "${dest}/include/audio"
        ${platform_commands}
        DEPENDS "${target}" xbe_recomp "${metadata}/insn_hooks.inc"
        VERBATIM)
endfunction()
