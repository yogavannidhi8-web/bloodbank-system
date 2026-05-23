#include "auth.h"
#include "utils.h"
#include "database.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>

#define MAX_SESSIONS 128
#define SESSION_EXPIRY_SECS (24 * 3600) // 24 hours

typedef struct {
    char token[TOKEN_LEN + 1];
    char username[64];
    time_t expires_at;
    int is_active;
} Session;

static Session session_table[MAX_SESSIONS];
static pthread_mutex_t session_mutex = PTHREAD_MUTEX_INITIALIZER;

void auth_hash_password(const char *password, const char *salt, char *hash_dest) {
    char combined[512];
    // Combine salt + password (prevents dictionary attacks)
    snprintf(combined, sizeof(combined), "%s%s", salt, password);
    sha256_hash(combined, hash_dest);
}

int auth_login(const char *username, const char *password, char *token_dest) {
    sqlite3_stmt *stmt = NULL;
    char sql[] = "SELECT admin_id, password_hash, salt, full_name FROM admins WHERE username = ?;";
    int rc;
    int matched = 0;
    int admin_id = -1;
    char db_hash[65];
    char db_salt[17];

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        return -2;
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Error: Failed to prepare login query: %s\n", sqlite3_errmsg(db));
        pthread_mutex_unlock(&db_mutex);
        return -2;
    }

    // Bind username
    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        admin_id = sqlite3_column_int(stmt, 0);
        strncpy(db_hash, (const char *)sqlite3_column_text(stmt, 1), sizeof(db_hash) - 1);
        db_hash[sizeof(db_hash) - 1] = '\0';
        strncpy(db_salt, (const char *)sqlite3_column_text(stmt, 2), sizeof(db_salt) - 1);
        db_salt[sizeof(db_salt) - 1] = '\0';

        // Hash input password with the retrieved salt
        char computed_hash[65];
        auth_hash_password(password, db_salt, computed_hash);

        // Verify if hashes match
        if (strcmp(computed_hash, db_hash) == 0) {
            matched = 1;
        }
    }

    sqlite3_finalize(stmt);

    // Update last_login timestamp if matched
    if (matched) {
        char update_sql[] = "UPDATE admins SET last_login = datetime('now') WHERE admin_id = ?;";
        rc = sqlite3_prepare_v2(db, update_sql, -1, &stmt, NULL);
        if (rc == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, admin_id);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }

    pthread_mutex_unlock(&db_mutex);

    if (!matched) {
        return -1; // Invalid credentials
    }

    // Generate session token
    char session_token[TOKEN_LEN + 1];
    generate_token(session_token, TOKEN_LEN);

    // Store in active session table
    pthread_mutex_lock(&session_mutex);
    int stored = 0;
    time_t now = time(NULL);

    // 1. Try to find an empty or expired slot
    for (int i = 0; i < MAX_SESSIONS; ++i) {
        if (!session_table[i].is_active || session_table[i].expires_at < now) {
            strncpy(session_table[i].token, session_token, TOKEN_LEN);
            session_table[i].token[TOKEN_LEN] = '\0';
            strncpy(session_table[i].username, username, sizeof(session_table[i].username) - 1);
            session_table[i].username[sizeof(session_table[i].username) - 1] = '\0';
            session_table[i].expires_at = now + SESSION_EXPIRY_SECS;
            session_table[i].is_active = 1;
            stored = 1;
            break;
        }
    }

    pthread_mutex_unlock(&session_mutex);

    if (!stored) {
        fprintf(stderr, "Error: Server out of session memory slots.\n");
        return -2;
    }

    // Return session token back to caller
    strcpy(token_dest, session_token);
    return 0;
}

void auth_logout(const char *token) {
    pthread_mutex_lock(&session_mutex);
    for (int i = 0; i < MAX_SESSIONS; ++i) {
        if (session_table[i].is_active && strcmp(session_table[i].token, token) == 0) {
            session_table[i].is_active = 0;
            break;
        }
    }
    pthread_mutex_unlock(&session_mutex);
}

int auth_validate_token(const char *token, char *username_dest) {
    pthread_mutex_lock(&session_mutex);
    time_t now = time(NULL);

    for (int i = 0; i < MAX_SESSIONS; ++i) {
        if (session_table[i].is_active && strcmp(session_table[i].token, token) == 0) {
            if (session_table[i].expires_at > now) {
                // Token is active and valid
                if (username_dest != NULL) {
                    strcpy(username_dest, session_table[i].username);
                }
                pthread_mutex_unlock(&session_mutex);
                return 0; // Authorized!
            } else {
                // Expired token
                session_table[i].is_active = 0;
                break;
            }
        }
    }

    pthread_mutex_unlock(&session_mutex);
    return -1; // Unauthorized
}

int auth_seed_default_admin(void) {
    int count = db_get_row_count("admins");
    if (count == -1) {
        return -1;
    }

    // If admins already exist, nothing to do
    if (count > 0) {
        return 0;
    }

    printf("Database is empty. Seeding default root admin account...\n");

    // Generate random 16-char hex salt
    char salt[17];
    generate_salt(salt, SALT_LEN);

    // Hash the default password "admin123"
    char hash[65];
    auth_hash_password("admin123", salt, hash);

    sqlite3_stmt *stmt = NULL;
    char sql[] = "INSERT INTO admins (username, password_hash, salt, full_name) VALUES ('admin', ?, ?, 'System Administrator');";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Error: Failed to prepare seed statement: %s\n", sqlite3_errmsg(db));
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    sqlite3_bind_text(stmt, 1, hash, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, salt, -1, SQLITE_STATIC);

    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        fprintf(stderr, "Error: Failed to execute seed statement: %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);

    printf("Default admin seeded. Username: admin | Password: admin123\n");
    return 0;
}
