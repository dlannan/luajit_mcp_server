cmake_minimum_required(VERSION 3.10)

include_directories(${CMAKE_CURRENT_SOURCE_DIR})

# LuaJIT MCP DLL
add_library(server_luajit SHARED diagnostics.cpp engine.cpp execution.cpp lifecycle.cpp protocol.cpp snapshot.cpp sources.cpp tools.cpp server_luajit.cpp)

target_link_libraries(server_luajit PRIVATE mcp)

target_include_directories(server_luajit PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)

if(OPENSSL_FOUND)
    target_link_libraries(server_luajit PRIVATE ${OPENSSL_LIBRARIES})
endif()
