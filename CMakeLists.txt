cmake_minimum_required(VERSION 3.21)
project(MockNFe VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(OpenSSL REQUIRED)
find_package(LibXml2 REQUIRED)
find_package(SQLite3 REQUIRED)
find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)
find_package(wxWidgets REQUIRED COMPONENTS core base)
find_path(HTTPLIB_INCLUDE_DIR httplib.h)
# No vcpkg, a cpp-httplib é só o httplib.h. No Debian e no Ubuntu, há também uma biblioteca.
find_library(HTTPLIB_LIBRARY cpp-httplib)

# A do Ubuntu 22.04 (0.10.3) é antiga e não tem o que o ClassServidor usa. Sem uma que sirva, baixa esta.
set(httplib_incluir "${HTTPLIB_INCLUDE_DIR}")
set(httplib_biblioteca "${HTTPLIB_LIBRARY}")
set(httplib_serve "")
if(HTTPLIB_INCLUDE_DIR)
    file(STRINGS "${HTTPLIB_INCLUDE_DIR}/httplib.h" httplib_serve REGEX "set_header_writer" LIMIT_COUNT 1)
endif()
if(NOT httplib_serve)
    set(httplib_versao 0.73.0)
    set(httplib_incluir "${CMAKE_BINARY_DIR}/cpp-httplib-${httplib_versao}")
    set(httplib_biblioteca "") # é de outra versão
    message(STATUS "cpp-httplib instalada ausente ou antiga: usando a ${httplib_versao}, do GitHub")
    file(DOWNLOAD
        "https://raw.githubusercontent.com/yhirose/cpp-httplib/v${httplib_versao}/httplib.h"
        "${httplib_incluir}/httplib.h"
        EXPECTED_HASH SHA256=e319edbd4013038d77ed4ed682f82f9c143a656da5cd06cd7546495da76a6363
        TLS_VERIFY ON)
endif()

add_library(MockNFeComum STATIC
    src/ClassAssinatura.cpp
    src/ClassCertificado.cpp
    src/ClassDocZip.cpp
    src/ClassNotaRecebida.cpp
    src/ClassNotaTeste.cpp
    src/ClassSoap.cpp
    src/ClassXml.cpp
    src/Util.cpp)
target_include_directories(MockNFeComum PUBLIC src)
# Antes das pastas do sistema, onde pode estar a antiga.
target_include_directories(MockNFeComum BEFORE PUBLIC ${httplib_incluir})
target_link_libraries(MockNFeComum PUBLIC OpenSSL::SSL OpenSSL::Crypto LibXml2::LibXml2 ZLIB::ZLIB Threads::Threads)
if(httplib_biblioteca)
    target_link_libraries(MockNFeComum PUBLIC ${httplib_biblioteca})
endif()
if(MSVC)
    target_compile_options(MockNFeComum PUBLIC /utf-8 /W3 /bigobj)
    target_compile_definitions(MockNFeComum PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(MockNFeComum PUBLIC ws2_32 crypt32)
else()
    target_compile_options(MockNFeComum PUBLIC -Wall -Wextra)
endif()

add_executable(MockNFe WIN32
    src/main.cpp
    src/AppMockNFe.cpp
    src/ClassBanco.cpp
    src/ClassConferencia.cpp
    src/ClassConsumo.cpp
    src/ClassDistribuicao.cpp
    src/ClassEsquemas.cpp
    src/ClassResposta.cpp
    src/ClassSefaz.cpp
    src/ClassSefazDistribuicao.cpp
    src/ClassSefazEventos.cpp
    src/ClassServidor.cpp
    src/ClassSimulacao.cpp
    src/FrameNotaRecebida.cpp
    src/FramePrincipal.cpp)
target_include_directories(MockNFe SYSTEM PRIVATE ${wxWidgets_INCLUDE_DIRS})
target_compile_definitions(MockNFe PRIVATE ${wxWidgets_DEFINITIONS})
target_compile_options(MockNFe PRIVATE ${wxWidgets_CXX_FLAGS})
target_link_directories(MockNFe PRIVATE ${wxWidgets_LIBRARY_DIRS})
target_link_libraries(MockNFe PRIVATE MockNFeComum SQLite::SQLite3 ${wxWidgets_LIBRARIES})

# O MockNFe lê os esquemas oficiais da pasta ao lado dele.
add_custom_command(TARGET MockNFe POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_SOURCE_DIR}/esquemas $<TARGET_FILE_DIR:MockNFe>/esquemas)

add_executable(MockNFeCliente
    cliente/main.cpp
    cliente/ClassEventoTeste.cpp)
target_link_libraries(MockNFeCliente PRIVATE MockNFeComum)

# Faz o Windows entregar os caminhos com acento em UTF-8.
if(WIN32)
    target_sources(MockNFe PRIVATE src/utf8.manifest)
    target_sources(MockNFeCliente PRIVATE src/utf8.manifest)
endif()
