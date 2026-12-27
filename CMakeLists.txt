cmake_minimum_required(VERSION 3.24)
project(ShadowWiki VERSION 0.1.0 LANGUAGES CXX)
include(FetchContent)
include(GNUInstallDirs)
option(SHADOWWIKI_DESKTOP "Build the Markdown desktop application" ${PROJECT_IS_TOP_LEVEL})
option(SHADOWWIKI_TESTS "Build private-display and headless tests" ${PROJECT_IS_TOP_LEVEL})
option(SHADOWWIKI_MARKDOWN "Include the folder source" ${SHADOWWIKI_DESKTOP})
set(SHADOWWIKI_NUSKI_ROOT "" CACHE PATH "Use a local Nuski checkout")
set(SHADOWWIKI_VERSION "${PROJECT_VERSION}" CACHE STRING "Shadow Wiki release version")
set(SHADOWWIKI_BUNDLE_VERSION "${PROJECT_VERSION}" CACHE STRING "Numeric macOS bundle version")
set(SHADOWWIKI_MACOS_ICON "" CACHE FILEPATH "Optional macOS bundle icon (.icns)")
include(cmake/Dependencies.cmake)
function(wiki_target name)
  target_compile_features(${name} PUBLIC cxx_std_20)
  if(MSVC)
    target_compile_options(${name} PRIVATE /utf-8 /W4 /permissive-)
  else()
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()

add_library(shadowwiki_reader STATIC src/article.cpp src/model.cpp src/reader.cpp
    src/rich_blocks.cpp src/rich_code.cpp src/chrome.cpp src/session.cpp src/editor.cpp)
add_library(ShadowWiki::Reader ALIAS shadowwiki_reader)
wiki_target(shadowwiki_reader)
target_include_directories(shadowwiki_reader PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(shadowwiki_reader PUBLIC Nuski::richtext nlohmann_json::nlohmann_json PRIVATE Nuski::desktop)
target_precompile_headers(shadowwiki_reader PRIVATE <nlohmann/json.hpp>)

if(SHADOWWIKI_MARKDOWN OR SHADOWWIKI_DESKTOP OR SHADOWWIKI_TESTS)
  enable_language(C)
  include(cmake/Markdown.cmake)
  add_library(shadowwiki_markdown STATIC src/markdown.cpp src/folder.cpp)
  add_library(ShadowWiki::Markdown ALIAS shadowwiki_markdown)
  wiki_target(shadowwiki_markdown)
  target_link_libraries(shadowwiki_markdown PUBLIC ShadowWiki::Reader PRIVATE shadowwiki_md4c)
  target_precompile_headers(shadowwiki_markdown PRIVATE <nlohmann/json.hpp>)
endif()

if(SHADOWWIKI_DESKTOP)
  add_executable(shadow-wiki WIN32 MACOSX_BUNDLE src/main.cpp)
  wiki_target(shadow-wiki)
  target_compile_definitions(shadow-wiki PRIVATE SHADOWWIKI_VERSION="${SHADOWWIKI_VERSION}")
  target_link_libraries(shadow-wiki PRIVATE ShadowWiki::Markdown Nuski::app)
  set_target_properties(shadow-wiki PROPERTIES
    OUTPUT_NAME "shadow-wiki"
    MACOSX_BUNDLE_BUNDLE_NAME "Shadow Wiki"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.cyberfracture.shadowwiki"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${SHADOWWIKI_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${SHADOWWIKI_BUNDLE_VERSION}"
    MACOSX_BUNDLE_COPYRIGHT "Copyright © 2026 Cyber System Technologies LLC"
  )
  if(MSVC)
    target_link_options(shadow-wiki PRIVATE /ENTRY:mainCRTStartup)
  endif()
  if(WIN32)
    target_sources(shadow-wiki PRIVATE packaging/windows/shadow-wiki.rc)
    target_include_directories(shadow-wiki PRIVATE packaging/windows packaging/icons)
  elseif(APPLE AND SHADOWWIKI_MACOS_ICON)
    get_filename_component(shadowwiki_icon_name "${SHADOWWIKI_MACOS_ICON}" NAME)
    target_sources(shadow-wiki PRIVATE "${SHADOWWIKI_MACOS_ICON}")
    set_source_files_properties("${SHADOWWIKI_MACOS_ICON}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(shadow-wiki PROPERTIES MACOSX_BUNDLE_ICON_FILE "${shadowwiki_icon_name}")
  endif()
  install(TARGETS shadow-wiki BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES LICENSE THIRD_PARTY.md README.md .shadow-wiki.json CONTRIBUTING.md CLA.md CORPORATE-CLA.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/shadow-wiki)
  install(DIRECTORY docs LICENSES examples cmake DESTINATION ${CMAKE_INSTALL_DATADIR}/shadow-wiki)
  if(UNIX AND NOT APPLE)
    install(FILES packaging/linux/com.cyberfracture.shadowwiki.desktop
      DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES packaging/linux/com.cyberfracture.shadowwiki.metainfo.xml
      DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo
      RENAME com.cyberfracture.shadowwiki.appdata.xml)
    install(FILES packaging/icons/shadow-wiki-512.png
      DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps
      RENAME com.cyberfracture.shadowwiki.png)
    install(FILES packaging/icons/shadow-wiki.svg
      DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
      RENAME com.cyberfracture.shadowwiki.svg)
    install(FILES LICENSE THIRD_PARTY.md
      DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/shadow-wiki)
    install(DIRECTORY LICENSES/
      DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/shadow-wiki)
  endif()
  if(PROJECT_IS_TOP_LEVEL)
    set(CPACK_GENERATOR TGZ)
    set(CPACK_PACKAGE_FILE_NAME "shadow-wiki-${SHADOWWIKI_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
    include(CPack)
  endif()
endif()

if(SHADOWWIKI_TESTS)
  enable_testing()
  foreach(name article folder reader)
    add_executable(${name}-tests tests/${name}.cpp)
    wiki_target(${name}-tests)
    target_link_libraries(${name}-tests PRIVATE ShadowWiki::Markdown Nuski::app)
    add_test(NAME shadow-wiki-${name} COMMAND ${name}-tests)
    set_tests_properties(shadow-wiki-${name} PROPERTIES TIMEOUT 60)
  endforeach()
endif()
if(SHADOWWIKI_TESTS AND SHADOWWIKI_DESKTOP)
  add_test(NAME shadow-wiki-version COMMAND shadow-wiki --version)
  add_test(NAME shadow-wiki-cli COMMAND shadow-wiki "${CMAKE_CURRENT_SOURCE_DIR}" --check)
  add_test(NAME shadow-wiki-example COMMAND shadow-wiki "${CMAKE_CURRENT_SOURCE_DIR}/examples/field-notes" --check)
  add_test(NAME shadow-wiki-search COMMAND shadow-wiki --project "${CMAKE_CURRENT_SOURCE_DIR}" --search "Shadow Wiki")
endif()
