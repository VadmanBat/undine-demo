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
find_package(Qt6 COMPONENTS Widgets Network REQUIRED)

if (NOT TARGET undine::undine)
    add_subdirectory("${UNDINE_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/undine_build")
endif ()

add_executable(${PROJECT_NAME}
        src/main.cpp
        src/app/query-mode.hpp
        src/app/main-window.cpp
        src/app/main-window.hpp
        src/app/main-window-ui.cpp
        src/app/main-window-table.cpp
        src/app/main-window-regions.cpp
        src/app/main-window-check.cpp
        src/app/window-format.hpp
        src/app/decimal-spin.hpp
        src/app/guarantee.hpp
        src/app/table-copy.hpp
        src/ai/water-chapter.cpp
        src/ai/water-chapter.hpp
        src/ai/reference.cpp
        src/ai/reference.hpp
        src/ai/trace-export.cpp
        src/ai/trace-export.hpp
        src/ai/llama-session.cpp
        src/ai/llama-session-chat.cpp
        src/ai/llama-session.hpp
        src/ai/agent-session.cpp
        src/ai/agent-session.hpp
        src/ai/math-paint.cpp
        src/ai/math-paint.hpp
        src/ai/chat-view.cpp
        src/ai/chat-view.hpp
        src/ai/ai-exam.cpp
        src/ai/ai-exam.hpp
        src/ai/explain-panel.cpp
        src/ai/explain-panel.hpp
        src/ai/explain-smoke.cpp
        src/ai/water-tools.cpp
        src/ai/water-tools.hpp
        src/ai/formulas.cpp
        src/ai/formulas.hpp
        src/ai/formulas-props.cpp
        src/ai/formulas-flow.cpp
        src/ai/formulas-phase.cpp
        src/ai/formulas-plant.cpp
        src/vessel/vessel-view.cpp
        src/vessel/vessel-view.hpp
        src/vessel/vessel-field.hpp
        src/vessel/wave-surface.hpp
        src/vessel/wave-surface.cpp
        src/vessel/vessel-waves.cpp
        src/vessel/vessel-surface.cpp
        src/vessel/vessel-particles.cpp
        src/vessel/vessel-state.cpp
        src/vessel/vessel-target.cpp
        src/vessel/vessel-motion.cpp
        src/vessel/vessel-advance.cpp
        src/vessel/vessel-paint-body.cpp
        src/vessel/vessel-paint-edge.cpp
        src/vessel/vessel-paint-specks.cpp
)
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(${PROJECT_NAME} PRIVATE undine::undine Qt6::Widgets Qt6::Network)
target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_20)
target_compile_definitions(${PROJECT_NAME} PRIVATE
        "UNDINE_DEMO_ROOT=\"${CMAKE_CURRENT_SOURCE_DIR}\"")

# Windows ищет DLL сначала рядом с exe. CLion-профиль без тулчейна UCRT64
# не кладёт C:/msys64/ucrt64/bin в PATH запуска, и загрузчик даёт 0xC0000135.
if (WIN32)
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
