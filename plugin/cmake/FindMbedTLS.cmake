# Overrides the FindMbedTLS modules of libdatachannel and libSRTP so they use
# the Mbed TLS built from source by Dependencies.cmake, never a system copy
# (e.g. Homebrew's), which would make the plugin depend on that install.

if(NOT TARGET mbedtls)
    message(FATAL_ERROR "FindMbedTLS: Mbed TLS must be added with FetchContent first")
endif()

foreach(pair IN ITEMS "MbedTLS;mbedtls" "MbedX509;mbedx509" "MbedCrypto;mbedcrypto")
    list(GET pair 0 name)
    list(GET pair 1 target)
    if(NOT TARGET MbedTLS::${name})
        add_library(MbedTLS::${name} INTERFACE IMPORTED GLOBAL)
        set_target_properties(MbedTLS::${name} PROPERTIES INTERFACE_LINK_LIBRARIES ${target})
    endif()
endforeach()

set(MbedTLS_FOUND TRUE)
set(MBEDTLS_FOUND TRUE)
set(MbedTLS_VERSION 3.6.7)
set(MbedTLS_INCLUDE_DIR "${mbedtls_SOURCE_DIR}/include")
set(MBEDTLS_INCLUDE_DIRS "${mbedtls_SOURCE_DIR}/include")
set(MbedTLS_LIBRARIES mbedtls mbedx509 mbedcrypto)
set(MBEDTLS_LIBRARIES mbedtls mbedx509 mbedcrypto)
