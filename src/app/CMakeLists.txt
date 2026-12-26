find_package(Qt6 6.8 REQUIRED COMPONENTS Concurrent Widgets Svg SvgWidgets)

qt_standard_project_setup()

set(cines_piece_svgs)
foreach(piece pawn knight bishop rook queen king)
  foreach(colour white black)
    list(APPEND cines_piece_svgs "${CMAKE_SOURCE_DIR}/assets/pieces/${piece}_${colour}.svg")
  endforeach()
endforeach()

# Everything except main.cpp lives in a library so the UI tests can drive the
# same widgets the application does. A test target cannot link an executable.
#
# SvgWidgets is here because QGraphicsSvgItem lives in that module: the board
# renders from SVG at whatever scale the window happens to be, rather than from
# pixmaps that would blur when resized.
qt_add_library(cines_app STATIC
  MatchClock.cpp
  MatchClock.hpp
  GameArchive.cpp
  GameArchive.hpp
  GameAnalysis.cpp
  GameAnalysis.hpp
  ReviewPanel.cpp
  ReviewPanel.hpp
  Study.cpp
  Study.hpp
  StudyDialogs.cpp
  StudyDialogs.hpp
  PositionEditor.cpp
  Training.cpp
  Training.hpp
  Engine.cpp
  Engine.hpp
  NewGameDialog.cpp
  NewGameDialog.hpp
  MainWindow.cpp
  MainWindow.hpp
  BoardScene.cpp
  BoardScene.hpp
  BoardView.cpp
  BoardView.hpp
  BoardGeometry.hpp
  CapturedTray.cpp
  CapturedTray.hpp
  GameController.cpp
  GameController.hpp
  MoveListModel.cpp
  MoveListModel.hpp
  PieceRenderer.cpp
  PieceRenderer.hpp
  PromotionDialog.cpp
  PromotionDialog.hpp
  Theme.cpp
  Theme.hpp
)

qt_add_resources(cines_app "pieces"
  PREFIX "/pieces"
  BASE "${CMAKE_SOURCE_DIR}/assets/pieces"
  FILES ${cines_piece_svgs}
)

qt_add_resources(cines_app "openings"
  PREFIX "/study"
  BASE "${CMAKE_SOURCE_DIR}/assets"
  FILES "${CMAKE_SOURCE_DIR}/assets/openings.tsv"
)

qt_add_resources(cines_app "practice"
  PREFIX "/practice"
  BASE "${CMAKE_SOURCE_DIR}/assets"
  FILES "${CMAKE_SOURCE_DIR}/assets/tactics.tsv"
)

target_include_directories(cines_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(cines_app PUBLIC
  cines::core
  Qt6::Concurrent
  Qt6::Widgets
  Qt6::Svg
  Qt6::SvgWidgets
)

if(CINES_BUILD_MULTIPLAYER)
  target_sources(cines_app PRIVATE NetworkDialog.cpp NetworkDialog.hpp)
  target_link_libraries(cines_app PUBLIC cines_network)
endif()

target_link_libraries(cines_app PRIVATE cines_warnings)

target_compile_definitions(cines_app PUBLIC
  # The full string, so an rc build says so in its About box.
  CINES_VERSION_STRING="${CINES_FULL_VERSION}"
  # Catches string literals implicitly converted to QString, which is an
  # allocation per call that the compiler can point out for free.
  QT_NO_CAST_FROM_ASCII
)

qt_add_executable(cines main.cpp)
target_link_libraries(cines PRIVATE cines_app cines_warnings)

# Renders a position to a PNG with no window, which is how the README
# screenshot is produced and how a board change can be looked at on a machine
# with no display.
qt_add_executable(cines_board_snapshot "${CMAKE_SOURCE_DIR}/tools/board_snapshot.cpp")
target_link_libraries(cines_board_snapshot PRIVATE cines_app cines_warnings)
set_target_properties(cines_board_snapshot PROPERTIES MACOSX_BUNDLE FALSE)

# --- Packaging metadata -----------------------------------------------------
#
# Set here rather than in the release workflow so the bundle is correct from
# the start: macdeployqt needs a real .app to work on, and linuxdeploy cannot
# build an AppDir without a desktop entry and an icon.

if(APPLE)
  set_target_properties(cines PROPERTIES
    MACOSX_BUNDLE TRUE
    OUTPUT_NAME "CINES"
    MACOSX_BUNDLE_BUNDLE_NAME "CINES"
    MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.sanketsudake.cines"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_ICON_FILE "cines.icns"
    MACOSX_BUNDLE_COPYRIGHT "Copyright 2026 Sanket Sudake. Apache-2.0."
  )

  # No if(EXISTS) guard: the icon is committed, and a rename should fail the
  # configure rather than quietly produce a release build with no icon.
  set(cines_icns "${CMAKE_SOURCE_DIR}/packaging/cines.icns")
  target_sources(cines PRIVATE "${cines_icns}")
  set_source_files_properties("${cines_icns}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")

elseif(WIN32)
  set_target_properties(cines PROPERTIES WIN32_EXECUTABLE TRUE)

  # Generated rather than committed, so the version in the executable's
  # properties is the version CMake was given. The comment in the template
  # used to claim this happened; now it does.
  string(REPLACE "." "," CINES_VERSION_COMMAS "${PROJECT_VERSION},0")
  configure_file("${CMAKE_SOURCE_DIR}/packaging/cines.rc.in" "${CMAKE_CURRENT_BINARY_DIR}/cines.rc" @ONLY)
  target_sources(cines PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/cines.rc")

else()
  include(GNUInstallDirs)
  set(desktop_id io.github.sanketsudake.cines)
  target_compile_definitions(cines PRIVATE CINES_DESKTOP_ID="${desktop_id}")
  install(TARGETS cines RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES "${CMAKE_SOURCE_DIR}/packaging/cines.desktop"
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications RENAME "${desktop_id}.desktop")
  install(FILES "${CMAKE_SOURCE_DIR}/packaging/cines.png"
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/256x256/apps RENAME "${desktop_id}.png")
  install(FILES "${CMAKE_SOURCE_DIR}/packaging/${desktop_id}.metainfo.xml"
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/metainfo)
  install(FILES "${CMAKE_SOURCE_DIR}/LICENSE" "${CMAKE_SOURCE_DIR}/NOTICE"
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/licenses/cines)
endif()

# The opt-in Specular harness drives the same Qt widgets as the application.
option(CINES_BUILD_VERIFICATION "Build the offscreen session trace harness" OFF)
if(CINES_BUILD_VERIFICATION)
  find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
  add_executable(cines_trace
    "${CMAKE_SOURCE_DIR}/verification/harness/src/sessions.cpp"
    "${CMAKE_SOURCE_DIR}/verification/harness/src/probes.cpp")
  target_link_libraries(cines_trace PRIVATE cines_app Qt6::Test cines_warnings)
endif()
