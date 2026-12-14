# Запрещает сборку в каталоге с исходным кодом: только out-of-source
# (cmake -S . -B build).

get_filename_component(_sk_src "${CMAKE_SOURCE_DIR}" REALPATH)
get_filename_component(_sk_bin "${CMAKE_BINARY_DIR}" REALPATH)

if(_sk_src STREQUAL _sk_bin)
    message(FATAL_ERROR
        "Сборка в каталоге исходного кода запрещена.\n"
        "Используйте отдельный каталог: cmake -S . -B build\n"
        "Удалите созданные файлы: CMakeCache.txt и CMakeFiles/")
endif()
