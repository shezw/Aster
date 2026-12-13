# Aster | A S T E R | Pure-CMake binary-to-C array generator for Web DevTools UI | 2026-12-12
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
file(READ "${INPUT}" _hex HEX)
string(LENGTH "${_hex}" _hex_len)
math(EXPR _byte_len "${_hex_len} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
file(WRITE "${OUTPUT}"
  "/* Generated from src/inspector/ui/devtools.html - do not edit */\n"
  "#include <stddef.h>\n"
  "const unsigned char aster_inspector_ui_html[] = {\n${_bytes}\n0x00\n};\n"
  "const size_t aster_inspector_ui_html_len = ${_byte_len}u;\n")
