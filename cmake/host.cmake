# The portable core, for the host.
option(SANITIZE "Check memory use and undefined behaviour" OFF)

add_compile_options(-g -Wall -Wextra)
if(SANITIZE)
    set(sanitizers -fsanitize=address,undefined -fno-sanitize-recover=all)
    add_compile_options(-O1 ${sanitizers})
    add_link_options(${sanitizers})
else()
    add_compile_options(-O2)
endif()

add_library(upstream OBJECT ${LZMA_SOURCES})
target_compile_options(upstream PRIVATE ${LZMA_OPTIONS})
target_include_directories(upstream PRIVATE ${LZMA_INCLUDES})
add_library(core OBJECT core/lzmacore.c)
# host_client also exchanges files with the Amiga build in its tests.
add_executable(host_client tests/test_library.c)
add_executable(test_core tests/test_core.c)
add_executable(test_corpus tests/test_corpus.c)
foreach(test host_client test_core test_corpus)
    target_include_directories(${test} PRIVATE ${LZMA_API} core)
    target_compile_definitions(${test} PRIVATE LZMA_API_STATIC)
    target_sources(${test} PRIVATE $<TARGET_OBJECTS:upstream> $<TARGET_OBJECTS:core>)
endforeach()

add_test(NAME core COMMAND test_core)
add_test(NAME library COMMAND host_client)
add_test(NAME corpus COMMAND test_corpus ${PROJECT_SOURCE_DIR}/tests/)
