#include "database.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define MKDIR(dir) _mkdir(dir)
#else
#include <sys/stat.h>
#define MKDIR(dir) mkdir(dir, 0755)
#endif

// Define global handles
sqlite3 *db = NULL;
pthread_mutex_t db_mutex = PTHREAD_MUTEX_INITIALIZER;

static const char *schema_sql =
    // Enforce foreign key constraints
    "PRAGMA foreign_keys = ON;\n"

    // 1. Admins Table
    "CREATE TABLE IF NOT EXISTS admins (\n"
    "    admin_id        INTEGER PRIMARY KEY AUTOINCREMENT,\n"
    "    username        TEXT    NOT NULL UNIQUE,\n"
    "    password_hash   TEXT    NOT NULL,\n"
    "    salt            TEXT    NOT NULL,\n"
    "    full_name       TEXT    NOT NULL,\n"
    "    created_at      TEXT    NOT NULL DEFAULT (datetime('now')),\n"
    "    last_login      TEXT\n"
    ");\n"
    "CREATE UNIQUE INDEX IF NOT EXISTS idx_admins_username ON admins(username);\n"

    // 2. Donors Table
    "CREATE TABLE IF NOT EXISTS donors (\n"
    "    donor_id            INTEGER PRIMARY KEY AUTOINCREMENT,\n"
    "    full_name           TEXT    NOT NULL,\n"
    "    date_of_birth       TEXT    NOT NULL,\n"
    "    gender              TEXT    NOT NULL CHECK (gender IN ('Male', 'Female', 'Other')),\n"
    "    blood_group         TEXT    NOT NULL CHECK (blood_group IN ('A+', 'A-', 'B+', 'B-', 'AB+', 'AB-', 'O+', 'O-')),\n"
    "    phone               TEXT,\n"
    "    email               TEXT,\n"
    "    address             TEXT,\n"
    "    last_donation_date  TEXT,\n"
    "    is_eligible         INTEGER NOT NULL DEFAULT 1,\n"
    "    donation_status     TEXT    NOT NULL DEFAULT 'Pending',\n"
    "    medical_notes       TEXT,\n"
    "    created_at          TEXT    NOT NULL DEFAULT (datetime('now')),\n"
    "    updated_at          TEXT    NOT NULL DEFAULT (datetime('now'))\n"
    ");\n"
    "CREATE INDEX IF NOT EXISTS idx_donors_blood_group ON donors(blood_group);\n"
    "CREATE INDEX IF NOT EXISTS idx_donors_eligible ON donors(is_eligible);\n"

    // 3. Recipients Table
    "CREATE TABLE IF NOT EXISTS recipients (\n"
    "    recipient_id    INTEGER PRIMARY KEY AUTOINCREMENT,\n"
    "    full_name       TEXT    NOT NULL,\n"
    "    date_of_birth   TEXT    NOT NULL,\n"
    "    gender          TEXT    NOT NULL CHECK (gender IN ('Male', 'Female', 'Other')),\n"
    "    blood_group     TEXT    NOT NULL CHECK (blood_group IN ('A+', 'A-', 'B+', 'B-', 'AB+', 'AB-', 'O+', 'O-')),\n"
    "    phone           TEXT,\n"
    "    ward            TEXT,\n"
    "    attending_doctor TEXT,\n"
    "    diagnosis       TEXT,\n"
    "    urgency         TEXT    NOT NULL DEFAULT 'Normal' CHECK (urgency IN ('Normal', 'Urgent', 'Critical', '-')),\n"
    "    transaction_status TEXT NOT NULL DEFAULT 'Pending',\n"
    "    created_at      TEXT    NOT NULL DEFAULT (datetime('now')),\n"
    "    updated_at      TEXT    NOT NULL DEFAULT (datetime('now'))\n"
    ");\n"
    "CREATE INDEX IF NOT EXISTS idx_recipients_blood_group ON recipients(blood_group);\n"
    "CREATE INDEX IF NOT EXISTS idx_recipients_urgency ON recipients(urgency);\n"

    // 4. Blood Inventory Table
    "CREATE TABLE IF NOT EXISTS blood_inventory (\n"
    "    unit_id         INTEGER PRIMARY KEY AUTOINCREMENT,\n"
    "    blood_group     TEXT    NOT NULL CHECK (blood_group IN ('A+', 'A-', 'B+', 'B-', 'AB+', 'AB-', 'O+', 'O-')),\n"
    "    component_type  TEXT    NOT NULL DEFAULT 'Whole Blood' CHECK (component_type IN ('Whole Blood', 'Packed RBC', 'Platelets', 'Plasma', 'Cryoprecipitate')),\n"
    "    volume_ml       INTEGER NOT NULL DEFAULT 450,\n"
    "    collection_date TEXT    NOT NULL,\n"
    "    expiry_date     TEXT    NOT NULL,\n"
    "    status          TEXT    NOT NULL DEFAULT 'Available' CHECK (status IN ('Available', 'Reserved', 'Dispensed', 'Expired', 'Discarded')),\n"
    "    donor_id        INTEGER,\n"
    "    storage_location TEXT   DEFAULT 'Main Fridge',\n"
    "    created_at      TEXT    NOT NULL DEFAULT (datetime('now')),\n"
    "    FOREIGN KEY (donor_id) REFERENCES donors(donor_id) ON DELETE SET NULL\n"
    ");\n"
    "CREATE INDEX IF NOT EXISTS idx_inventory_blood_group ON blood_inventory(blood_group);\n"
    "CREATE INDEX IF NOT EXISTS idx_inventory_status ON blood_inventory(status);\n"
    "CREATE INDEX IF NOT EXISTS idx_inventory_expiry ON blood_inventory(expiry_date);\n"

    // 5. Transactions Table
    "CREATE TABLE IF NOT EXISTS transactions (\n"
    "    transaction_id  INTEGER PRIMARY KEY AUTOINCREMENT,\n"
    "    unit_id         INTEGER NOT NULL,\n"
    "    recipient_id    INTEGER NOT NULL,\n"
    "    admin_id        INTEGER,\n"
    "    transaction_type TEXT   NOT NULL DEFAULT 'Dispense' CHECK (transaction_type IN ('Request', 'Dispense', 'Return', 'Discard')),\n"
    "    status          TEXT    NOT NULL DEFAULT 'Pending' CHECK (status IN ('Pending', 'Approved', 'Completed', 'Cancelled')),\n"
    "    notes           TEXT,\n"
    "    created_at      TEXT    NOT NULL DEFAULT (datetime('now')),\n"
    "    completed_at    TEXT,\n"
    "    FOREIGN KEY (unit_id) REFERENCES blood_inventory(unit_id),\n"
    "    FOREIGN KEY (recipient_id) REFERENCES recipients(recipient_id),\n"
    "    FOREIGN KEY (admin_id) REFERENCES admins(admin_id)\n"
    ");\n"
    "CREATE INDEX IF NOT EXISTS idx_transactions_status ON transactions(status);\n"
    "CREATE INDEX IF NOT EXISTS idx_transactions_date ON transactions(created_at);\n"

    // 6. Triggers to auto-update inventory unit status, recipient status/urgency, and donor status when transaction is completed
    "CREATE TRIGGER IF NOT EXISTS trg_dispense_insert\n"
    "AFTER INSERT ON transactions\n"
    "WHEN NEW.status = 'Completed' AND NEW.transaction_type = 'Dispense'\n"
    "BEGIN\n"
    "    UPDATE blood_inventory SET status = 'Dispensed' WHERE unit_id = NEW.unit_id;\n"
    "    UPDATE recipients SET urgency = '-', transaction_status = 'transaction done' WHERE recipient_id = NEW.recipient_id;\n"
    "    UPDATE donors SET donation_status = 'Blood Donated', last_donation_date = date('now') WHERE donor_id = (SELECT donor_id FROM blood_inventory WHERE unit_id = NEW.unit_id);\n"
    "END;\n"
    "CREATE TRIGGER IF NOT EXISTS trg_dispense_update\n"
    "AFTER UPDATE ON transactions\n"
    "WHEN NEW.status = 'Completed' AND NEW.transaction_type = 'Dispense'\n"
    "BEGIN\n"
    "    UPDATE blood_inventory SET status = 'Dispensed' WHERE unit_id = NEW.unit_id;\n"
    "    UPDATE recipients SET urgency = '-', transaction_status = 'transaction done' WHERE recipient_id = NEW.recipient_id;\n"
    "    UPDATE donors SET donation_status = 'Blood Donated', last_donation_date = date('now') WHERE donor_id = (SELECT donor_id FROM blood_inventory WHERE unit_id = NEW.unit_id);\n"
    "END;\n";

int db_init(const char *db_path) {
    char *err_msg = NULL;
    int rc;

    // Create the "data" directory if it doesn't exist
    // Using a copy of db_path to extract directory name is technically safest, but 
    // since the default is "data/bloodbank.db", we can safely create "data" folder directly.
    MKDIR("data");

    // Open connection
    pthread_mutex_lock(&db_mutex);
    rc = sqlite3_open(db_path, &db);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Error: Cannot open database: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        db = NULL;
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    // Execute schema SQL to create tables, indexes, and triggers
    rc = sqlite3_exec(db, schema_sql, 0, 0, &err_msg);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Error: Failed to create database schema: %s\n", err_msg);
        sqlite3_free(err_msg);
        sqlite3_close(db);
        db = NULL;
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    printf("Database initialized successfully at: %s\n", db_path);
    pthread_mutex_unlock(&db_mutex);
    return 0;
}

void db_close(void) {
    pthread_mutex_lock(&db_mutex);
    if (db != NULL) {
        sqlite3_close(db);
        db = NULL;
        printf("Database connection closed.\n");
    }
    pthread_mutex_unlock(&db_mutex);
}

int db_get_row_count(const char *table_name) {
    sqlite3_stmt *stmt = NULL;
    char query[256];
    int count = -1;

    snprintf(query, sizeof(query), "SELECT COUNT(*) FROM %s;", table_name);

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    int rc = sqlite3_prepare_v2(db, query, -1, &stmt, NULL);
    if (rc == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            count = sqlite3_column_int(stmt, 0);
        }
    } else {
        fprintf(stderr, "Error: Failed to prepare row count query: %s\n", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);
    return count;
}
