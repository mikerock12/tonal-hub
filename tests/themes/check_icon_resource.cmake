# O ícone do Natal precisa estar nos recursos do Tonalify (App::themedIcon). Os nomes dos
# recursos Qt ficam no executável em UTF-16 big-endian.
if(NOT EXISTS "${EXE}")
    message(FATAL_ERROR "executável ausente: ${EXE}")
endif()
file(READ "${EXE}" content HEX)
# "natal.png" em UTF-16BE
set(needle "006e006100740061006c002e0070006e0067")
string(FIND "${content}" "${needle}" position)
if(position EQUAL -1)
    message(FATAL_ERROR "theme-icons/natal.png não está nos recursos de ${EXE}")
endif()
message(STATUS "THEME_ICON_RESOURCE_PASS")
