set(CMAKE_AUTOMOC ON)
add_library(cines_network STATIC
  Wire.cpp Wire.hpp
  Storage.cpp Storage.hpp
  Room.cpp Room.hpp
)
target_include_directories(cines_network PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(cines_network PUBLIC cines::core Qt6::Core Qt6::Network Qt6::Sql Qt6::WebSockets
  PRIVATE OpenSSL::Crypto cines_warnings)
target_compile_definitions(cines_network PUBLIC CINES_MULTIPLAYER PRIVATE QT_NO_CAST_FROM_ASCII)
