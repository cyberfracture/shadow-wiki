FetchContent_Declare(shadowwiki_parser
  URL https://codeload.github.com/mity/md4c/tar.gz/refs/tags/release-0.5.2
  URL_HASH SHA256=55d0111d48fb11883aaee91465e642b8b640775a4d6993c2d0e7a8092758ef21
  SOURCE_SUBDIR no-subproject)
FetchContent_MakeAvailable(shadowwiki_parser)
add_library(shadowwiki_md4c STATIC "${shadowwiki_parser_SOURCE_DIR}/src/md4c.c")
target_include_directories(shadowwiki_md4c PUBLIC "${shadowwiki_parser_SOURCE_DIR}/src")
