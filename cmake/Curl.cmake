# libcurl for the games through a server (docs/handbook/10-server.md): HTTPS and WebSocket, nothing else.
# Included by Dependencies.cmake on the platforms that have such games.
#
#   third_party/curl       CURL::libcurl
#   third_party/mbedtls    mbedtls          curl's encryption, except on Windows, which brings its own (Schannel)

# mbedTLS's own CMake file wants another submodule and Python. What the library is made of is only this.
if(NOT WIN32)
    find_package(Threads REQUIRED)
    file(GLOB _ge_mbedtls_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mbedtls/library/*.c")
    add_library(mbedtls STATIC EXCLUDE_FROM_ALL ${_ge_mbedtls_sources})
    target_include_directories(mbedtls SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mbedtls/include")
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
        set(HAVE_MBEDTLS_DES_CRYPT_ECB 0)
    endif()
    add_subdirectory(third_party/curl EXCLUDE_FROM_ALL SYSTEM)
endfunction()
_ge_add_curl()
