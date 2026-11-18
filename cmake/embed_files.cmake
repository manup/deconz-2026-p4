# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
# All rights reserved.
#
# The software in this package is published under the terms of the BSD
# style license a copy of which has been included with this distribution in
# the LICENSE.txt file.

# Writes a C table of the files under ROOT, for http_files.h, as the build's own step:
#   cmake -DROOT=<dir> -DEXCLUDE=<subdir> -DOUT=<file.c> -DHEADER=<name.h> -DFUNCTION=<name> -P embed_files.cmake
# Each file's path from ROOT, its type by its extension, its octets and its SHA-1 as the
# tag. A file of a type not listed stops the build: nothing is served that the table
# does not say the type of.

# not a CMake list: a type's own semicolon would split it
function(embed_type extension out)
    if (extension STREQUAL ".html")
        set(${out} "text/html; charset=utf-8" PARENT_SCOPE)
    elseif (extension STREQUAL ".css")
        set(${out} "text/css; charset=utf-8" PARENT_SCOPE)
    elseif (extension STREQUAL ".js")
        set(${out} "text/javascript; charset=utf-8" PARENT_SCOPE)
    elseif (extension STREQUAL ".json")
        set(${out} "application/json" PARENT_SCOPE)
    elseif (extension STREQUAL ".svg")
        set(${out} "image/svg+xml" PARENT_SCOPE)
    elseif (extension STREQUAL ".png")
        set(${out} "image/png" PARENT_SCOPE)
    elseif (extension STREQUAL ".ico")
        set(${out} "image/x-icon" PARENT_SCOPE)
    else ()
        set(${out} "" PARENT_SCOPE)
    endif ()
endfunction()

file(GLOB_RECURSE files LIST_DIRECTORIES false RELATIVE "${ROOT}" "${ROOT}/*")
list(SORT files)
set(arrays "")
set(rows "")
set(index 0)

foreach(file IN LISTS files)
    if (EXCLUDE AND file MATCHES "^${EXCLUDE}/")
        continue()
    endif ()

    if (file MATCHES "(^|/)\\.")
        continue()
    endif ()

    get_filename_component(extension "${file}" LAST_EXT)
    embed_type("${extension}" type)

    if (type STREQUAL "")
        message(FATAL_ERROR "embed_files: ${file} has no type the table knows")
    endif ()

    file(READ "${ROOT}/${file}" hex HEX)
    file(SHA1 "${ROOT}/${file}" sha1)
    string(LENGTH "${hex}" hexLength)
    math(EXPR length "${hexLength} / 2")

    if (length EQUAL 0)
        set(octets "0")
    else ()
        string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," octets "${hex}")
        string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n    " octets "${octets}")
    endif ()

    string(LENGTH "/${file}" pathLength)
    string(APPEND arrays "/* ${file} */\nstatic const uint8_t s_file${index}[] = {\n    ${octets}\n};\n\n")
    string(APPEND rows "    {\"/${file}\", ${pathLength}, \"${type}\", s_file${index}, ${length}, \"\\\"${sha1}\\\"\"},\n")
    math(EXPR index "${index} + 1")
endforeach ()

set(text "/* Made by cmake/embed_files.cmake from ${ROOT}: not to be edited. */\n\n#include \"${HEADER}\"\n\n${arrays}")
string(APPEND text "static const HttpFile s_files[] = {\n${rows}};\n\n")
string(APPEND text "static const HttpFiles s_table = {s_files, ${index}};\n\n")
string(APPEND text "const HttpFiles *${FUNCTION}(void)\n{\n    return &s_table;\n}\n")

# rewritten only when it changes, so an unchanged page rebuilds nothing
if (EXISTS "${OUT}")
    file(READ "${OUT}" before)

    if (before STREQUAL text)
        return()
    endif ()
endif ()

file(WRITE "${OUT}" "${text}")
