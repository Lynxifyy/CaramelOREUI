# Turns a list of files into a single C++ translation unit exposing them as
# byte arrays. The shared object then has no external asset dependency: the
# fonts are in the .so, so a mod folder cannot ship a half-copied install.
function(caramel_embed_assets target)
    set(out_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
    set(out_file "${out_dir}/EmbeddedAssets.cpp")
    set(decl_file "${out_dir}/EmbeddedAssets.h")
    file(MAKE_DIRECTORY "${out_dir}")

    set(entries "")
    foreach(path IN LISTS ARGN)
        get_filename_component(name "${path}" NAME)
        string(MAKE_C_IDENTIFIER "asset_${name}" symbol)
        file(READ "${path}" hex HEX)
        string(LENGTH "${hex}" hex_len)
        math(EXPR size "${hex_len} / 2")
        # Emit in 32-byte chunks so the generated file stays readable.
        string(REGEX REPLACE "([0-9a-f]{64})" "\\1\n" body "${hex}")
        string(REGEX REPLACE "([0-9a-f]{2})" "0x\\1, " body "${body}")
        string(APPEND entries
            "extern const unsigned char ${symbol}[] = {\n${body}\n};\n"
            "extern const unsigned long ${symbol}_size = ${size}UL;\n")
        string(APPEND declarations
            "extern const unsigned char ${symbol}[];\n"
            "extern const unsigned long ${symbol}_size;\n")
    endforeach()

    file(WRITE "${out_file}" "${entries}")
    file(WRITE "${decl_file}" "#pragma once\n${declarations}")
    target_sources(${target} PRIVATE "${out_file}")
    target_include_directories(${target} PRIVATE "${out_dir}")
    set_source_files_properties("${out_file}" PROPERTIES COMPILE_OPTIONS "-w")
endfunction()
