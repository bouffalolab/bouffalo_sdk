cmake_minimum_required(VERSION 3.15)
find_package(bouffalo_sdk REQUIRED HINTS $ENV{BL_SDK_BASE})
sdk_add_include_directories(.)
foreach(symbol IN ITEMS bflb_aes_link_update bflb_pka_init bflb_sha_link_init)
    sdk_add_link_options(-Wl,--wrap=${symbol})
endforeach()
target_sources(app PRIVATE crypto_test.c test_aes.c test_aead.c test_ec.c test_hash.c)
sdk_set_main_file(main.c)
project(mbedtls_crypto)

# __VERSION__ alone does not distinguish toolchain distributions with the same GCC version.
execute_process(COMMAND "${CMAKE_C_COMPILER}" --version
    RESULT_VARIABLE crypto_test_compiler_result
    OUTPUT_VARIABLE crypto_test_compiler_banner
    OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT crypto_test_compiler_result STREQUAL "0")
    message(FATAL_ERROR "Cannot identify the crypto test compiler")
endif()
string(REGEX MATCH "^[^\r\n]+" crypto_test_compiler_id "${crypto_test_compiler_banner}")
string(LENGTH "${crypto_test_compiler_id}" crypto_test_compiler_id_length)
if(NOT crypto_test_compiler_id OR crypto_test_compiler_id_length GREATER 256)
    message(FATAL_ERROR "Invalid crypto test compiler identity")
endif()
string(REPLACE "\\" "\\\\" crypto_test_compiler_id "${crypto_test_compiler_id}")
string(REPLACE "\"" "\\\"" crypto_test_compiler_id "${crypto_test_compiler_id}")
string(REPLACE ";" "\\;" crypto_test_compiler_id "${crypto_test_compiler_id}")
target_compile_definitions(app PRIVATE "CRYPTO_TEST_COMPILER_ID=\"${crypto_test_compiler_id}\"")
