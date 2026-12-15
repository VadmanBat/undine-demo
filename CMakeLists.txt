cmake_minimum_required(VERSION 3.21)

# Top-level only: MSYS2 moc DLL search (0xC0000135 without ucrt64/bin).
if (CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    include("${CMAKE_CURRENT_LIST_DIR}/cmake/msys-qt-env.cmake")
endif ()

project(undine-demo VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# Qt6 из MSYS2 UCRT64. Другой MinGW с этими библиотеками не слинкуется.
if (NOT CMAKE_CXX_COMPILER MATCHES "[Uu][Cc][Rr][Tt]64")
    message(FATAL_ERROR
            "Нужен компилятор MSYS2 UCRT64 (C:/msys64/ucrt64/bin/g++.exe).\n"
            "CMake preset: debug или release. Сейчас: ${CMAKE_CXX_COMPILER}")
endif ()

set(UNDINE_ROOT "C:/cpp/projects/static-libs/undine" CACHE PATH "Исходники undine")
if (NOT EXISTS "${UNDINE_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR "undine не найден: UNDINE_ROOT=${UNDINE_ROOT}")
endif ()

if (NOT Qt6_DIR)
    if (EXISTS "C:/msys64/ucrt64/lib/cmake/Qt6/Qt6Config.cmake")
        set(Qt6_DIR "C:/msys64/ucrt64/lib/cmake/Qt6" CACHE PATH "Qt6 CMake package dir")
        list(PREPEND CMAKE_PREFIX_PATH "C:/msys64/ucrt64")
    endif ()
endif ()
find_package(Qt6 COMPONENTS Widgets Network Charts DataVisualization REQUIRED)

if (NOT TARGET undine::undine)
    add_subdirectory("${UNDINE_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/undine_build")
endif ()

set(UNDINE_MIN_VERSION "1.1.0")
file(STRINGS "${UNDINE_ROOT}/CMakeLists.txt" _undine_project REGEX "^project\\(undine VERSION [0-9.]+")
if (_undine_project MATCHES "VERSION ([0-9.]+)" AND CMAKE_MATCH_1 VERSION_LESS UNDINE_MIN_VERSION)
    message(WARNING "Нужен undine ${UNDINE_MIN_VERSION} или новее, найден ${CMAKE_MATCH_1} (${UNDINE_ROOT})")
endif ()

include(cmake/sources.cmake)
add_executable(${PROJECT_NAME} ${UNDINE_DEMO_SOURCES})

target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(${PROJECT_NAME} PRIVATE undine::undine Qt6::Widgets Qt6::Network Qt6::Charts
        Qt6::DataVisualization)
target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_20)
target_compile_definitions(${PROJECT_NAME} PRIVATE
        "UNDINE_DEMO_ROOT=\"${CMAKE_CURRENT_SOURCE_DIR}\"")

# Windows ищет DLL сначала рядом с exe. CLion-профиль без тулчейна UCRT64
# не кладёт C:/msys64/ucrt64/bin в PATH запуска, и загрузчик даёт 0xC0000135.
if (WIN32)
    # Двойной щелчок и запуск из IDE не открывают консоль. Qt даёт WinMain,
    # который вызывает main. Команды вроде --self-check сами цепляются к консоли родителя.
    set_target_properties(${PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE TRUE OUTPUT_NAME undine)
    set(UNDINE_WIN_ICON "${CMAKE_CURRENT_SOURCE_DIR}/data/icons/undine.rc")
    target_sources(${PROJECT_NAME} PRIVATE "${UNDINE_WIN_ICON}")
    set_source_files_properties("${UNDINE_WIN_ICON}" PROPERTIES
            OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/data/icons/undine.ico"
            COMPILE_FLAGS "--include-dir=${CMAKE_CURRENT_SOURCE_DIR}/data/icons")
    if (NOT _MSYS_UCRT_BIN)
        set(_MSYS_UCRT_BIN "C:/msys64/ucrt64/bin")
    endif ()
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_MSYS_UCRT_BIN}")
    if (WINDEPLOYQT_EXECUTABLE)
        set(_QT_OFFSCREEN "C:/msys64/ucrt64/share/qt6/plugins/platforms/qoffscreen.dll")
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E env "PATH=${_MSYS_UCRT_BIN}"
                    "${WINDEPLOYQT_EXECUTABLE}"
                    --release
                    --compiler-runtime
                    --no-translations
                    --no-opengl-sw
                    "$<TARGET_FILE:${PROJECT_NAME}>"
                COMMAND "${CMAKE_COMMAND}" -E make_directory
                    "$<TARGET_FILE_DIR:${PROJECT_NAME}>/platforms"
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${_QT_OFFSCREEN}"
                    "$<TARGET_FILE_DIR:${PROJECT_NAME}>/platforms/qoffscreen.dll"
                COMMAND "${CMAKE_COMMAND}"
                    "-DOBJDUMP=${_MSYS_UCRT_BIN}/objdump.exe"
                    "-DRUNTIME_DIR=${_MSYS_UCRT_BIN}"
                    "-DDEST=$<TARGET_FILE_DIR:${PROJECT_NAME}>"
                    "-DROOT=$<TARGET_FILE:${PROJECT_NAME}>"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/copy-runtime-dlls.cmake"
                COMMENT "Copy Qt runtime next to the executable"
                VERBATIM)
    endif ()
endif ()

if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${PROJECT_NAME} PRIVATE
            -Wall -Wextra -Wpedantic
            -finput-charset=UTF-8
            -fexec-charset=UTF-8
    )
endif ()

