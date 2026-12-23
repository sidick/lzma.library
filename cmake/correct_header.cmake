# Corrects a header made by sfdc:  cmake -DINPUT=... -DOUTPUT=... -P correct_header.cmake
file(READ ${INPUT} text)

string(REPLACE "**       All Rights Reserved\n" "**   BSD 2-Clause License: see LICENSE\n" text "${text}")
if(text MATCHES "Amiga, Inc|All Rights Reserved")
    message(FATAL_ERROR "${INPUT} has a copyright notice that is not ours")
endif()

# A 64-bit result needs a macro of its own: see lzma_amiga.h.
string(REGEX REPLACE "LP([0-3])\\((0x[0-9a-f]*, (uint64_t|lzma_vli),)" "LZMA_LP\\1_64(\\2" text "${text}")
if(text MATCHES "[^A-Z_]LP[0-9A-Z]*\\(0x[0-9a-f]*, *(uint64_t|lzma_vli),")
    message(FATAL_ERROR "${INPUT} has a 64-bit result without a macro of its own")
endif()

# lzma.h says that nothing throws, so the C++ prototypes must say so too.
if(INPUT MATCHES "_protos\\.h$")
    string(REGEX REPLACE "(\n[a-z][^\n]*[^a-zA-Z0-9_]lzma_[a-z0-9_A]+\\([^\n]*\\));" "\\1 LZMA_AMIGA_NOTHROW;" text "${text}")
    if(NOT text MATCHES "LZMA_AMIGA_NOTHROW;")
        message(FATAL_ERROR "sfdc has changed the layout of ${INPUT}")
    endif()
endif()
file(WRITE ${OUTPUT} "${text}")
