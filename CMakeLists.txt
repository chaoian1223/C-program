cmake_minimum_required(VERSION 3.16)
project(PersonalFinanceWin32 C)

set(CMAKE_C_STANDARD 11)

add_executable(PersonalFinance WIN32
    src/main.c
    src/finance_lib.c
    src/fx_api.c
    src/db.c
    src/charts.c
    src/ui_main.c
    third_party/sqlite/sqlite3.c
    third_party/cjson/cJSON.c
)

target_include_directories(PersonalFinance PRIVATE
    src
    third_party/sqlite
    third_party/cjson
    third_party/curl/include
)

target_compile_definitions(PersonalFinance PRIVATE
    UNICODE
    _UNICODE
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    target_compile_options(PersonalFinance PRIVATE /utf-8 /W3)
    target_link_libraries(PersonalFinance PRIVATE
        "${CMAKE_SOURCE_DIR}/third_party/curl/lib/libcurl.lib"
        user32 gdi32 comctl32 comdlg32
    )
else()
    target_link_libraries(PersonalFinance PRIVATE
        "${CMAKE_SOURCE_DIR}/third_party/curl/lib/libcurl.dll.a"
        user32 gdi32 comctl32 comdlg32 m
    )
endif()

add_custom_command(TARGET PersonalFinance POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/third_party/curl/libcurl-x64.dll"
        $<TARGET_FILE_DIR:PersonalFinance>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/third_party/curl/curl-ca-bundle.crt"
        $<TARGET_FILE_DIR:PersonalFinance>
)
