# Guard the presentation/application boundary without a terminal or compiler.
# Application headers currently expose some persistence types transitively;
# this check prevents direct persistence includes, calls, and connection access.
file(GLOB tui_sources "${SOURCE_ROOT}/src/tui/*.c" "${SOURCE_ROOT}/src/tui/*.h")
foreach(source IN LISTS tui_sources)
    file(READ "${source}" content)
    if(content MATCHES "#[ \t]*include[ \t]*[<\"]db/"
       OR content MATCHES "apl_[a-z_]*repository_[a-z_]+[ \t\r\n]*\\("
       OR content MATCHES "apl_outcome_correction_(list|append|free_list)[ \t\r\n]*\\("
       OR content MATCHES "apl_db_[a-z_]+[ \t\r\n]*\\("
       OR content MATCHES "sqlite3_[a-z_]+[ \t\r\n]*\\("
       OR content MATCHES "app[ \t\r\n]*->[ \t\r\n]*db")
        message(FATAL_ERROR "Presentation bypasses application services: ${source}")
    endif()
endforeach()
