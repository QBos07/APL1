#ifndef APL_DB_SQLITE_UTIL_H
#define APL_DB_SQLITE_UTIL_H

#include <sqlite3.h>
#include <stddef.h>

/* SQL fragments for compile-time column names and parameter placeholders.
 * Values still go through sqlite3_bind_*; empty search strings match all text.
 * The date range is for non-null YYYY-MM-DD columns. Keeping the column bare
 * allows SQLite to seek within a team/date index even with optional bounds. */
#define APL_DB_SQL_CONTAINS(column, parameter) "instr(lower(" column "), lower(" parameter ")) > 0"
#define APL_DB_SQL_DAY_RANGE(column, from, to)                                                     \
    column " BETWEEN coalesce(nullif(" from ", ''), '0000-00-00') "                                \
           "AND coalesce(nullif(" to ", ''), '9999-99-99')"
#define APL_DB_SQL_OPTIONAL_RANGE(column, from, to)                                                \
    "(" from " = '' OR " column " >= " from ") AND (" to " = '' OR " column " <= " to ")"

/** Copy a SQLite text column into a fixed-size buffer.
 *
 * SQL NULL becomes an empty string. The result is always NUL-terminated and
 * truncated to fit. */
void apl_db_copy_column_text(sqlite3_stmt *statement, int column, char *out, size_t out_size);

#endif /* APL_DB_SQLITE_UTIL_H */
