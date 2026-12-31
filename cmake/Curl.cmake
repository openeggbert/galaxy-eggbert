# libcurl for the games through a server (docs/handbook/10-server.md): HTTPS and WebSocket, nothing else.
# Included by Dependencies.cmake on the platforms that have such games.
#
#   third_party/curl       CURL::libcurl
#   third_party/mbedtls    mbedtls          curl's encryption, except on Windows, which brings its own (Schannel)
#
# mbedTLS is in three folders: mbedtls (TLS and certificates), tf-psa-crypto (what encrypts) and
# mbedtls-generated (the files its makers write with Python and Perl, copied from their release).
# tools/update_mbedtls.sh brings all three to another release.

# mbedTLS's own CMake file wants two more submodules, Python and Perl. What the library is made of is only this.
if(NOT WIN32)
    find_package(Threads REQUIRED)
    set(_ge_tls "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mbedtls")
    set(_ge_crypto "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tf-psa-crypto")
    set(_ge_generated "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mbedtls-generated")

    file(STRINGS "${_ge_tls}/include/mbedtls/build_info.h" _ge_tls_version REGEX "MBEDTLS_VERSION_STRING ")
    file(STRINGS "${_ge_generated}/VERSION.txt" _ge_generated_version)
    if(NOT _ge_tls_version MATCHES "\"${_ge_generated_version}\"")
        message(FATAL_ERROR "third_party/mbedtls is not ${_ge_generated_version} as third_party/mbedtls-generated is. "
                            "After a git pull: git submodule update --init --depth 1. "
                            "For a newer mbedTLS: tools/update_mbedtls.sh")
    endif()

    file(GLOB _ge_mbedtls_sources CONFIGURE_DEPENDS
        "${_ge_tls}/library/*.c"
        "${_ge_crypto}/core/*.c"
        "${_ge_crypto}/drivers/builtin/src/*.c"
        "${_ge_crypto}/extras/*.c"
        "${_ge_crypto}/platform/*.c"
        "${_ge_crypto}/utilities/*.c"
        "${_ge_generated}/*/*.c")
    add_library(mbedtls STATIC EXCLUDE_FROM_ALL ${_ge_mbedtls_sources})
    target_include_directories(mbedtls
        SYSTEM PUBLIC
            "${_ge_tls}/include"
            "${_ge_crypto}/include"
            "${_ge_crypto}/drivers/builtin/include"
        PRIVATE
            "${_ge_tls}/library"
            "${_ge_crypto}/core"
            "${_ge_crypto}/dispatch"
            "${_ge_crypto}/drivers/builtin/src"
            "${_ge_crypto}/extras"
            "${_ge_crypto}/platform"
            "${_ge_crypto}/utilities"
            "${_ge_generated}/mbedtls"
            "${_ge_generated}/tf-psa-crypto")
    # Two threads of the game use it: one asks the server, the other carries the match. These change the
    # library's structures, so whoever uses it has to know them too.
    target_compile_definitions(mbedtls PUBLIC MBEDTLS_THREADING_C MBEDTLS_THREADING_PTHREAD)
    target_link_libraries(mbedtls PUBLIC Threads::Threads)
endif()

# A function, so that what is set for curl stays with curl.
function(_ge_add_curl)
    set(BUILD_TESTING OFF)
    set(BUILD_CURL_EXE OFF)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_STATIC_LIBS ON)
    set(BUILD_EXAMPLES OFF)
    set(BUILD_LIBCURL_DOCS OFF)
    set(BUILD_MISC_DOCS OFF)
    set(ENABLE_CURL_MANUAL OFF)
    set(CURL_DISABLE_INSTALL ON)
    set(CURL_ENABLE_EXPORT_TARGET OFF)

    # What is not needed. Nothing is taken from the machine that builds, so every build is the same.
    foreach(_unused ALTSVC AWS BASIC_AUTH BEARER_AUTH BINDLOCAL COOKIES DICT DIGEST_AUTH DOH FILE FTP GOPHER
                    HSTS HTTP_AUTH IMAP IPFS KERBEROS_AUTH LDAP LDAPS MIME MQTT NEGOTIATE_AUTH NETRC POP3
                    PROXY RTSP SMTP TELNET TFTP)
        set(CURL_DISABLE_${_unused} ON)
    endforeach()
    foreach(_unused CURL_USE_LIBPSL CURL_USE_LIBSSH2 CURL_USE_LIBSSH CURL_USE_GSSAPI CURL_USE_PKGCONFIG
                    CURL_USE_CMAKECONFIG USE_NGHTTP2 USE_LIBIDN2 ENABLE_UNIX_SOCKETS PICKY_COMPILER)
        set(${_unused} OFF)
    endforeach()
    # These curl reads from the cache only. Where the certificates are is found when the game runs
    # (Net/ServerConnection.cpp).
    foreach(_unused ZLIB BROTLI ZSTD)
        set(CURL_${_unused} OFF CACHE STRING "" FORCE)
    endforeach()
    set(CURL_CA_BUNDLE none CACHE STRING "" FORCE)
    set(CURL_CA_PATH none CACHE STRING "" FORCE)

    set(CURL_USE_OPENSSL OFF)
    if(WIN32)
        set(CURL_USE_SCHANNEL ON)
    else()
        set(CURL_USE_MBEDTLS ON)
        # What curl would look for on the system: the library above.
        set(MBEDTLS_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mbedtls/include")
        set(MBEDTLS_LIBRARY mbedtls)
        set(MBEDX509_LIBRARY mbedtls)
        set(MBEDCRYPTO_LIBRARY mbedtls)
    endif()
    add_subdirectory(third_party/curl EXCLUDE_FROM_ALL SYSTEM)
endfunction()
_ge_add_curl()
