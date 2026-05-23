#ifndef DATABASE_H
#define DATABASE_H

#include <sqlite3.h>
#include <pthread.h>

// Global database handle and mutex for thread safety
extern sqlite3 *db;
extern pthread_mutex_t db_mutex;

/**
 * @brief Initializes the database connection and runs the schema setup.
 * 
 * @param db_path The path to the SQLite database file (e.g. "data/bloodbank.db").
 * @return int 0 on success, non-zero on error.
 */
int db_init(const char *db_path);

/**
 * @brief Closes the database connection.
 */
void db_close(void);

/**
 * @brief Helper to check if a table is empty or count rows in a table.
 * 
 * @param table_name Name of the table.
 * @return int The row count, or -1 on error.
 */
int db_get_row_count(const char *table_name);

#endif /* DATABASE_H */
