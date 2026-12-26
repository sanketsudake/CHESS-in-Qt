set(CMAKE_AUTOMOC ON)
add_library(cines_network STATIC
  Client.cpp Client.hpp
  Server.cpp Server.hpp
  Pairing.cpp Pairing.hpp
  Wire.cpp Wire.hpp
  Storage.cpp Storage.hpp
  Room.cpp Room.hpp
)
target_include_directories(cines_network PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(cines_network PUBLIC cines::core Qt6::Core Qt6::Network Qt6::Sql Qt6::WebSockets
  PRIVATE OpenSSL::Crypto cines_warnings)
target_compile_definitions(cines_network PUBLIC CINES_MULTIPLAYER PRIVATE QT_NO_CAST_FROM_ASCII)

add_executable(cines-roomd roomd.cpp)
target_link_libraries(cines-roomd PRIVATE cines_network cines_warnings)
target_compile_definitions(cines-roomd PRIVATE QT_NO_CAST_FROM_ASCII)
