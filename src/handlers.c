#include "handlers.h"
#include "database.h"
#include "auth.h"
#include "utils.h"
#include <cJSON.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ============================================================================
// STATIC FILE SERVING WITH ROUTING FALLBACK
// ============================================================================

static const char *get_mime_type(const char *path) {
    if (strstr(path, ".html")) return "text/html";
    if (strstr(path, ".css")) return "text/css";
    if (strstr(path, ".js")) return "application/javascript";
    if (strstr(path, ".png")) return "image/png";
    if (strstr(path, ".jpg") || strstr(path, ".jpeg")) return "image/jpeg";
    if (strstr(path, ".ico")) return "image/x-icon";
    if (strstr(path, ".svg")) return "image/svg+xml";
    return "text/plain";
}

int serve_static_file(struct MHD_Connection *connection, const char *url) {
    char filepath[512];
    
    // 1. Determine local file path mapping
    if (strcmp(url, "/") == 0 || strcmp(url, "") == 0) {
        snprintf(filepath, sizeof(filepath), "frontend/index.html");
    } else if (strcmp(url, "/dashboard") == 0) {
        snprintf(filepath, sizeof(filepath), "frontend/dashboard.html");
    } else if (strcmp(url, "/donors") == 0) {
        snprintf(filepath, sizeof(filepath), "frontend/donors.html");
    } else if (strcmp(url, "/recipients") == 0) {
        snprintf(filepath, sizeof(filepath), "frontend/recipients.html");
    } else if (strcmp(url, "/transactions") == 0) {
        snprintf(filepath, sizeof(filepath), "frontend/transactions.html");
    } else {
        // Strip leading slash for relative asset mapping
        snprintf(filepath, sizeof(filepath), "frontend/%s", url + 1);
    }

    // 2. Open and read static asset
    FILE *file = fopen(filepath, "rb");
    if (!file) {
        // Fallback: If asset not found, serve index.html for SPA routing
        file = fopen("frontend/index.html", "rb");
        if (!file) {
            const char *err = "404 Not Found";
            struct MHD_Response *response = MHD_create_response_from_buffer(strlen(err), (void *)err, MHD_RESPMEM_PERSISTENT);
            int ret = MHD_queue_response(connection, MHD_HTTP_NOT_FOUND, response);
            MHD_destroy_response(response);
            return ret;
        }
        strcpy(filepath, "frontend/index.html");
    }

    // 3. Get file size
    fseek(file, 0, SEEK_END);
    long filesize = ftell(file);
    fseek(file, 0, SEEK_SET);

    // 4. Allocate and read content
    char *buffer = malloc(filesize);
    if (!buffer) {
        fclose(file);
        return MHD_NO;
    }
    size_t read_bytes = fread(buffer, 1, filesize, file);
    fclose(file);

    // 5. Build and send MHD Response
    struct MHD_Response *response = MHD_create_response_from_buffer(read_bytes, (void *)buffer, MHD_RESPMEM_MUST_COPY);
    free(buffer);

    MHD_add_response_header(response, "Content-Type", get_mime_type(filepath));
    
    // Add cache header for performance
    MHD_add_response_header(response, "Cache-Control", "no-cache, no-store, must-revalidate");

    int ret = MHD_queue_response(connection, MHD_HTTP_OK, response);
    MHD_destroy_response(response);
    return ret;
}

// ============================================================================
// AUTH HANDLERS
// ============================================================================

int handle_login(struct MHD_Connection *connection, const char *json_data) {
    cJSON *json = cJSON_Parse(json_data);
    if (!json) {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Invalid JSON body.\"}");
    }

    cJSON *user_node = cJSON_GetObjectItemCaseSensitive(json, "username");
    cJSON *pass_node = cJSON_GetObjectItemCaseSensitive(json, "password");

    if (!cJSON_IsString(user_node) || !cJSON_IsString(pass_node)) {
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Username and password must be strings.\"}");
    }

    char token[TOKEN_LEN + 1];
    int rc = auth_login(user_node->valuestring, pass_node->valuestring, token);
    cJSON_Delete(json);

    if (rc == 0) {
        char resp[256];
        snprintf(resp, sizeof(resp), "{\"success\":true,\"token\":\"%s\"}", token);
        return send_json_response(connection, MHD_HTTP_OK, resp);
    } else if (rc == -1) {
        return send_json_response(connection, MHD_HTTP_UNAUTHORIZED, "{\"error\":\"Invalid username or password.\"}");
    } else {
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database session error.\"}");
    }
}

int handle_logout(struct MHD_Connection *connection, const char *token) {
    auth_logout(token);
    return send_json_response(connection, MHD_HTTP_OK, "{\"success\":true}");
}

// ============================================================================
// DONORS CRUD
// ============================================================================

int handle_get_donors(struct MHD_Connection *connection) {
    sqlite3_stmt *stmt = NULL;
    char sql[] = "SELECT donor_id, full_name, date_of_birth, gender, blood_group, phone, email, address, last_donation_date, is_eligible, medical_notes, donation_status FROM donors ORDER BY donor_id DESC;";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Failed to query donors.\"}");
    }

    cJSON *arr = cJSON_CreateArray();

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddNumberToObject(item, "donor_id", sqlite3_column_int(stmt, 0));
        cJSON_AddStringToObject(item, "full_name", (const char *)sqlite3_column_text(stmt, 1));
        cJSON_AddStringToObject(item, "date_of_birth", (const char *)sqlite3_column_text(stmt, 2));
        cJSON_AddStringToObject(item, "gender", (const char *)sqlite3_column_text(stmt, 3));
        cJSON_AddStringToObject(item, "blood_group", (const char *)sqlite3_column_text(stmt, 4));
        
        const char *phone = (const char *)sqlite3_column_text(stmt, 5);
        cJSON_AddStringToObject(item, "phone", phone ? phone : "");
        
        const char *email = (const char *)sqlite3_column_text(stmt, 6);
        cJSON_AddStringToObject(item, "email", email ? email : "");
        
        const char *address = (const char *)sqlite3_column_text(stmt, 7);
        cJSON_AddStringToObject(item, "address", address ? address : "");
        
        const char *last_donation = (const char *)sqlite3_column_text(stmt, 8);
        cJSON_AddStringToObject(item, "last_donation_date", last_donation ? last_donation : "");
        
        cJSON_AddBoolToObject(item, "is_eligible", sqlite3_column_int(stmt, 9));
        
        const char *notes = (const char *)sqlite3_column_text(stmt, 10);
        cJSON_AddStringToObject(item, "medical_notes", notes ? notes : "");

        const char *don_status = (const char *)sqlite3_column_text(stmt, 11);
        cJSON_AddStringToObject(item, "donation_status", don_status ? don_status : "Pending");

        cJSON_AddItemToArray(arr, item);
    }

    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);

    char *json_str = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);

    int ret = send_json_response(connection, MHD_HTTP_OK, json_str);
    free(json_str);
    return ret;
}

int handle_create_donor(struct MHD_Connection *connection, const char *json_data) {
    cJSON *json = cJSON_Parse(json_data);
    if (!json) {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Invalid JSON.\"}");
    }

    cJSON *name = cJSON_GetObjectItemCaseSensitive(json, "full_name");
    cJSON *dob = cJSON_GetObjectItemCaseSensitive(json, "date_of_birth");
    cJSON *gender = cJSON_GetObjectItemCaseSensitive(json, "gender");
    cJSON *bg = cJSON_GetObjectItemCaseSensitive(json, "blood_group");
    cJSON *phone = cJSON_GetObjectItemCaseSensitive(json, "phone");
    cJSON *email = cJSON_GetObjectItemCaseSensitive(json, "email");
    cJSON *address = cJSON_GetObjectItemCaseSensitive(json, "address");
    cJSON *notes = cJSON_GetObjectItemCaseSensitive(json, "medical_notes");

    if (!cJSON_IsString(name) || !cJSON_IsString(dob) || !cJSON_IsString(gender) || !cJSON_IsString(bg)) {
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Missing required fields: full_name, date_of_birth, gender, blood_group.\"}");
    }

    sqlite3_stmt *stmt = NULL;
    char sql[] = "INSERT INTO donors (full_name, date_of_birth, gender, blood_group, phone, email, address, medical_notes) VALUES (?, ?, ?, ?, ?, ?, ?, ?);";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Statement prep failed.\"}");
    }

    sqlite3_bind_text(stmt, 1, name->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, dob->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, gender->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 4, bg->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 5, cJSON_IsString(phone) ? phone->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 6, cJSON_IsString(email) ? email->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 7, cJSON_IsString(address) ? address->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 8, cJSON_IsString(notes) ? notes->valuestring : NULL, -1, SQLITE_STATIC);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);
    cJSON_Delete(json);

    if (rc == SQLITE_DONE) {
        return send_json_response(connection, MHD_HTTP_CREATED, "{\"success\":true}");
    } else {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Failed to insert donor.\"}");
    }
}

int handle_update_donor(struct MHD_Connection *connection, int id, const char *json_data) {
    cJSON *json = cJSON_Parse(json_data);
    if (!json) {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Invalid JSON.\"}");
    }

    cJSON *name = cJSON_GetObjectItemCaseSensitive(json, "full_name");
    cJSON *dob = cJSON_GetObjectItemCaseSensitive(json, "date_of_birth");
    cJSON *gender = cJSON_GetObjectItemCaseSensitive(json, "gender");
    cJSON *bg = cJSON_GetObjectItemCaseSensitive(json, "blood_group");
    cJSON *phone = cJSON_GetObjectItemCaseSensitive(json, "phone");
    cJSON *email = cJSON_GetObjectItemCaseSensitive(json, "email");
    cJSON *address = cJSON_GetObjectItemCaseSensitive(json, "address");
    cJSON *notes = cJSON_GetObjectItemCaseSensitive(json, "medical_notes");
    cJSON *elig = cJSON_GetObjectItemCaseSensitive(json, "is_eligible");

    if (!cJSON_IsString(name) || !cJSON_IsString(dob) || !cJSON_IsString(gender) || !cJSON_IsString(bg) || !cJSON_IsBool(elig)) {
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Missing fields for update.\"}");
    }

    sqlite3_stmt *stmt = NULL;
    char sql[] = "UPDATE donors SET full_name = ?, date_of_birth = ?, gender = ?, blood_group = ?, phone = ?, email = ?, address = ?, medical_notes = ?, is_eligible = ?, updated_at = datetime('now') WHERE donor_id = ?;";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Statement prep failed.\"}");
    }

    sqlite3_bind_text(stmt, 1, name->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, dob->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, gender->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 4, bg->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 5, cJSON_IsString(phone) ? phone->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 6, cJSON_IsString(email) ? email->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 7, cJSON_IsString(address) ? address->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 8, cJSON_IsString(notes) ? notes->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 9, cJSON_IsTrue(elig) ? 1 : 0);
    sqlite3_bind_int(stmt, 10, id);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);
    cJSON_Delete(json);

    if (rc == SQLITE_DONE) {
        return send_json_response(connection, MHD_HTTP_OK, "{\"success\":true}");
    } else {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Update failed.\"}");
    }
}

int handle_delete_donor(struct MHD_Connection *connection, int id) {
    sqlite3_stmt *stmt = NULL;
    char sql[] = "DELETE FROM donors WHERE donor_id = ?;";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Delete prep failed.\"}");
    }

    sqlite3_bind_int(stmt, 1, id);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);

    if (rc == SQLITE_DONE) {
        return send_json_response(connection, MHD_HTTP_OK, "{\"success\":true}");
    } else {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Delete failed.\"}");
    }
}

// ============================================================================
// RECIPIENTS CRUD
// ============================================================================

int handle_get_recipients(struct MHD_Connection *connection) {
    sqlite3_stmt *stmt = NULL;
    char sql[] = "SELECT recipient_id, full_name, date_of_birth, gender, blood_group, phone, ward, attending_doctor, diagnosis, urgency, transaction_status FROM recipients ORDER BY recipient_id DESC;";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Query preparation failed.\"}");
    }

    cJSON *arr = cJSON_CreateArray();

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddNumberToObject(item, "recipient_id", sqlite3_column_int(stmt, 0));
        cJSON_AddStringToObject(item, "full_name", (const char *)sqlite3_column_text(stmt, 1));
        cJSON_AddStringToObject(item, "date_of_birth", (const char *)sqlite3_column_text(stmt, 2));
        cJSON_AddStringToObject(item, "gender", (const char *)sqlite3_column_text(stmt, 3));
        cJSON_AddStringToObject(item, "blood_group", (const char *)sqlite3_column_text(stmt, 4));

        const char *phone = (const char *)sqlite3_column_text(stmt, 5);
        cJSON_AddStringToObject(item, "phone", phone ? phone : "");
        
        const char *ward = (const char *)sqlite3_column_text(stmt, 6);
        cJSON_AddStringToObject(item, "ward", ward ? ward : "");
        
        const char *doctor = (const char *)sqlite3_column_text(stmt, 7);
        cJSON_AddStringToObject(item, "attending_doctor", doctor ? doctor : "");
        
        const char *diag = (const char *)sqlite3_column_text(stmt, 8);
        cJSON_AddStringToObject(item, "diagnosis", diag ? diag : "");
        
        cJSON_AddStringToObject(item, "urgency", (const char *)sqlite3_column_text(stmt, 9));

        const char *tx_status = (const char *)sqlite3_column_text(stmt, 10);
        cJSON_AddStringToObject(item, "transaction_status", tx_status ? tx_status : "Pending");

        cJSON_AddItemToArray(arr, item);
    }

    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);

    char *json_str = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);

    int ret = send_json_response(connection, MHD_HTTP_OK, json_str);
    free(json_str);
    return ret;
}

int handle_create_recipient(struct MHD_Connection *connection, const char *json_data) {
    cJSON *json = cJSON_Parse(json_data);
    if (!json) {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Invalid JSON.\"}");
    }

    cJSON *name = cJSON_GetObjectItemCaseSensitive(json, "full_name");
    cJSON *dob = cJSON_GetObjectItemCaseSensitive(json, "date_of_birth");
    cJSON *gender = cJSON_GetObjectItemCaseSensitive(json, "gender");
    cJSON *bg = cJSON_GetObjectItemCaseSensitive(json, "blood_group");
    cJSON *phone = cJSON_GetObjectItemCaseSensitive(json, "phone");
    cJSON *ward = cJSON_GetObjectItemCaseSensitive(json, "ward");
    cJSON *doctor = cJSON_GetObjectItemCaseSensitive(json, "attending_doctor");
    cJSON *diag = cJSON_GetObjectItemCaseSensitive(json, "diagnosis");
    cJSON *urgency = cJSON_GetObjectItemCaseSensitive(json, "urgency");

    if (!cJSON_IsString(name) || !cJSON_IsString(dob) || !cJSON_IsString(gender) || !cJSON_IsString(bg)) {
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Missing required fields.\"}");
    }

    sqlite3_stmt *stmt = NULL;
    char sql[] = "INSERT INTO recipients (full_name, date_of_birth, gender, blood_group, phone, ward, attending_doctor, diagnosis, urgency) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Statement prep failed.\"}");
    }

    sqlite3_bind_text(stmt, 1, name->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, dob->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, gender->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 4, bg->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 5, cJSON_IsString(phone) ? phone->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 6, cJSON_IsString(ward) ? ward->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 7, cJSON_IsString(doctor) ? doctor->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 8, cJSON_IsString(diag) ? diag->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 9, cJSON_IsString(urgency) ? urgency->valuestring : "Normal", -1, SQLITE_STATIC);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);
    cJSON_Delete(json);

    if (rc == SQLITE_DONE) {
        return send_json_response(connection, MHD_HTTP_CREATED, "{\"success\":true}");
    } else {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Failed to insert recipient.\"}");
    }
}

int handle_update_recipient(struct MHD_Connection *connection, int id, const char *json_data) {
    cJSON *json = cJSON_Parse(json_data);
    if (!json) {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Invalid JSON.\"}");
    }

    cJSON *name = cJSON_GetObjectItemCaseSensitive(json, "full_name");
    cJSON *dob = cJSON_GetObjectItemCaseSensitive(json, "date_of_birth");
    cJSON *gender = cJSON_GetObjectItemCaseSensitive(json, "gender");
    cJSON *bg = cJSON_GetObjectItemCaseSensitive(json, "blood_group");
    cJSON *phone = cJSON_GetObjectItemCaseSensitive(json, "phone");
    cJSON *ward = cJSON_GetObjectItemCaseSensitive(json, "ward");
    cJSON *doctor = cJSON_GetObjectItemCaseSensitive(json, "attending_doctor");
    cJSON *diag = cJSON_GetObjectItemCaseSensitive(json, "diagnosis");
    cJSON *urgency = cJSON_GetObjectItemCaseSensitive(json, "urgency");

    if (!cJSON_IsString(name) || !cJSON_IsString(dob) || !cJSON_IsString(gender) || !cJSON_IsString(bg) || !cJSON_IsString(urgency)) {
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Missing fields for update.\"}");
    }

    sqlite3_stmt *stmt = NULL;
    char sql[] = "UPDATE recipients SET full_name = ?, date_of_birth = ?, gender = ?, blood_group = ?, phone = ?, ward = ?, attending_doctor = ?, diagnosis = ?, urgency = ?, updated_at = datetime('now') WHERE recipient_id = ?;";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Statement prep failed.\"}");
    }

    sqlite3_bind_text(stmt, 1, name->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, dob->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, gender->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 4, bg->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 5, cJSON_IsString(phone) ? phone->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 6, cJSON_IsString(ward) ? ward->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 7, cJSON_IsString(doctor) ? doctor->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 8, cJSON_IsString(diag) ? diag->valuestring : NULL, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 9, urgency->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 10, id);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);
    cJSON_Delete(json);

    if (rc == SQLITE_DONE) {
        return send_json_response(connection, MHD_HTTP_OK, "{\"success\":true}");
    } else {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Update failed.\"}");
    }
}

int handle_delete_recipient(struct MHD_Connection *connection, int id) {
    sqlite3_stmt *stmt = NULL;
    char sql[] = "DELETE FROM recipients WHERE recipient_id = ?;";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Delete prep failed.\"}");
    }

    sqlite3_bind_int(stmt, 1, id);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);

    if (rc == SQLITE_DONE) {
        return send_json_response(connection, MHD_HTTP_OK, "{\"success\":true}");
    } else {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Delete failed.\"}");
    }
}

// ============================================================================
// INVENTORY MANAGEMENT
// ============================================================================

int handle_get_inventory(struct MHD_Connection *connection) {
    sqlite3_stmt *stmt = NULL;
    char sql[] = "SELECT i.unit_id, i.blood_group, i.component_type, i.volume_ml, i.collection_date, i.expiry_date, i.status, i.donor_id, i.storage_location, d.full_name FROM blood_inventory i LEFT JOIN donors d ON i.donor_id = d.donor_id ORDER BY i.expiry_date ASC;";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Query execution failed.\"}");
    }

    cJSON *arr = cJSON_CreateArray();

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddNumberToObject(item, "unit_id", sqlite3_column_int(stmt, 0));
        cJSON_AddStringToObject(item, "blood_group", (const char *)sqlite3_column_text(stmt, 1));
        cJSON_AddStringToObject(item, "component_type", (const char *)sqlite3_column_text(stmt, 2));
        cJSON_AddNumberToObject(item, "volume_ml", sqlite3_column_int(stmt, 3));
        cJSON_AddStringToObject(item, "collection_date", (const char *)sqlite3_column_text(stmt, 4));
        cJSON_AddStringToObject(item, "expiry_date", (const char *)sqlite3_column_text(stmt, 5));
        cJSON_AddStringToObject(item, "status", (const char *)sqlite3_column_text(stmt, 6));
        
        int is_null = (sqlite3_column_type(stmt, 7) == SQLITE_NULL);
        cJSON_AddNumberToObject(item, "donor_id", is_null ? -1 : sqlite3_column_int(stmt, 7));
        
        const char *loc = (const char *)sqlite3_column_text(stmt, 8);
        cJSON_AddStringToObject(item, "storage_location", loc ? loc : "");
        
        const char *d_name = (const char *)sqlite3_column_text(stmt, 9);
        cJSON_AddStringToObject(item, "donor_name", d_name ? d_name : "Anonymous");

        cJSON_AddItemToArray(arr, item);
    }

    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);

    char *json_str = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);

    int ret = send_json_response(connection, MHD_HTTP_OK, json_str);
    free(json_str);
    return ret;
}

int handle_add_unit(struct MHD_Connection *connection, const char *json_data) {
    cJSON *json = cJSON_Parse(json_data);
    if (!json) {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Invalid JSON.\"}");
    }

    cJSON *bg = cJSON_GetObjectItemCaseSensitive(json, "blood_group");
    cJSON *type = cJSON_GetObjectItemCaseSensitive(json, "component_type");
    cJSON *volume = cJSON_GetObjectItemCaseSensitive(json, "volume_ml");
    cJSON *col_date = cJSON_GetObjectItemCaseSensitive(json, "collection_date");
    cJSON *exp_date = cJSON_GetObjectItemCaseSensitive(json, "expiry_date");
    cJSON *donor_id = cJSON_GetObjectItemCaseSensitive(json, "donor_id");
    cJSON *location = cJSON_GetObjectItemCaseSensitive(json, "storage_location");

    if (!cJSON_IsString(bg) || !cJSON_IsString(type) || !cJSON_IsNumber(volume) || !cJSON_IsString(col_date) || !cJSON_IsString(exp_date)) {
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Missing required inventory fields.\"}");
    }

    sqlite3_stmt *stmt = NULL;
    char sql[] = "INSERT INTO blood_inventory (blood_group, component_type, volume_ml, collection_date, expiry_date, donor_id, storage_location) VALUES (?, ?, ?, ?, ?, ?, ?);";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Statement preparation failed.\"}");
    }

    sqlite3_bind_text(stmt, 1, bg->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, type->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 3, volume->valueint);
    sqlite3_bind_text(stmt, 4, col_date->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 5, exp_date->valuestring, -1, SQLITE_STATIC);
    
    if (cJSON_IsNumber(donor_id) && donor_id->valueint > 0) {
        sqlite3_bind_int(stmt, 6, donor_id->valueint);
    } else {
        sqlite3_bind_null(stmt, 6);
    }
    
    sqlite3_bind_text(stmt, 7, cJSON_IsString(location) ? location->valuestring : "Main Fridge", -1, SQLITE_STATIC);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    // Update the last_donation_date for the donor if donor_id is provided
    if (rc == SQLITE_DONE && cJSON_IsNumber(donor_id) && donor_id->valueint > 0) {
        char don_sql[] = "UPDATE donors SET last_donation_date = ? WHERE donor_id = ?;";
        rc = sqlite3_prepare_v2(db, don_sql, -1, &stmt, NULL);
        if (rc == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, col_date->valuestring, -1, SQLITE_STATIC);
            sqlite3_bind_int(stmt, 2, donor_id->valueint);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
        rc = SQLITE_DONE; // reset return status
    }

    pthread_mutex_unlock(&db_mutex);
    cJSON_Delete(json);

    if (rc == SQLITE_DONE) {
        return send_json_response(connection, MHD_HTTP_CREATED, "{\"success\":true}");
    } else {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Failed to register blood unit.\"}");
    }
}

int handle_update_unit(struct MHD_Connection *connection, int id, const char *json_data) {
    cJSON *json = cJSON_Parse(json_data);
    if (!json) {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Invalid JSON.\"}");
    }

    cJSON *status = cJSON_GetObjectItemCaseSensitive(json, "status");
    cJSON *location = cJSON_GetObjectItemCaseSensitive(json, "storage_location");

    if (!cJSON_IsString(status) || !cJSON_IsString(location)) {
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Status and location are required.\"}");
    }

    sqlite3_stmt *stmt = NULL;
    char sql[] = "UPDATE blood_inventory SET status = ?, storage_location = ? WHERE unit_id = ?;";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Statement prep failed.\"}");
    }

    sqlite3_bind_text(stmt, 1, status->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, location->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 3, id);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);
    cJSON_Delete(json);

    if (rc == SQLITE_DONE) {
        return send_json_response(connection, MHD_HTTP_OK, "{\"success\":true}");
    } else {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Update failed.\"}");
    }
}

int handle_inventory_summary(struct MHD_Connection *connection) {
    sqlite3_stmt *stmt = NULL;
    // Standard groups list to ensure all 8 groups exist in summary even if count is 0
    const char *groups[] = {"A+", "A-", "B+", "B-", "AB+", "AB-", "O+", "O-"};
    int group_counts[8] = {0};

    char sql[] = "SELECT blood_group, COUNT(*) FROM blood_inventory WHERE status = 'Available' GROUP BY blood_group;";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Query failed.\"}");
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *bg = (const char *)sqlite3_column_text(stmt, 0);
        int count = sqlite3_column_int(stmt, 1);
        for (int i = 0; i < 8; ++i) {
            if (strcmp(bg, groups[i]) == 0) {
                group_counts[i] = count;
                break;
            }
        }
    }

    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);

    cJSON *summary = cJSON_CreateObject();
    for (int i = 0; i < 8; ++i) {
        cJSON_AddNumberToObject(summary, groups[i], group_counts[i]);
    }

    char *json_str = cJSON_PrintUnformatted(summary);
    cJSON_Delete(summary);

    int ret = send_json_response(connection, MHD_HTTP_OK, json_str);
    free(json_str);
    return ret;
}

// ============================================================================
// TRANSACTION PROCESSING
// ============================================================================

int handle_get_transactions(struct MHD_Connection *connection) {
    sqlite3_stmt *stmt = NULL;
    char sql[] = "SELECT t.transaction_id, t.unit_id, t.recipient_id, t.admin_id, t.transaction_type, t.status, t.notes, t.created_at, t.completed_at, i.blood_group, r.full_name FROM transactions t JOIN blood_inventory i ON t.unit_id = i.unit_id JOIN recipients r ON t.recipient_id = r.recipient_id ORDER BY t.transaction_id DESC;";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Failed to load transaction records.\"}");
    }

    cJSON *arr = cJSON_CreateArray();

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddNumberToObject(item, "transaction_id", sqlite3_column_int(stmt, 0));
        cJSON_AddNumberToObject(item, "unit_id", sqlite3_column_int(stmt, 1));
        cJSON_AddNumberToObject(item, "recipient_id", sqlite3_column_int(stmt, 2));
        
        int is_null = (sqlite3_column_type(stmt, 3) == SQLITE_NULL);
        cJSON_AddNumberToObject(item, "admin_id", is_null ? -1 : sqlite3_column_int(stmt, 3));
        
        cJSON_AddStringToObject(item, "transaction_type", (const char *)sqlite3_column_text(stmt, 4));
        cJSON_AddStringToObject(item, "status", (const char *)sqlite3_column_text(stmt, 5));
        
        const char *notes = (const char *)sqlite3_column_text(stmt, 6);
        cJSON_AddStringToObject(item, "notes", notes ? notes : "");
        
        cJSON_AddStringToObject(item, "created_at", (const char *)sqlite3_column_text(stmt, 7));
        
        const char *completed = (const char *)sqlite3_column_text(stmt, 8);
        cJSON_AddStringToObject(item, "completed_at", completed ? completed : "");
        
        cJSON_AddStringToObject(item, "blood_group", (const char *)sqlite3_column_text(stmt, 9));
        cJSON_AddStringToObject(item, "recipient_name", (const char *)sqlite3_column_text(stmt, 10));

        cJSON_AddItemToArray(arr, item);
    }

    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);

    char *json_str = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);

    int ret = send_json_response(connection, MHD_HTTP_OK, json_str);
    free(json_str);
    return ret;
}

int handle_create_transaction(struct MHD_Connection *connection, const char *json_data) {
    cJSON *json = cJSON_Parse(json_data);
    if (!json) {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Invalid JSON.\"}");
    }

    cJSON *unit_id = cJSON_GetObjectItemCaseSensitive(json, "unit_id");
    cJSON *recip_id = cJSON_GetObjectItemCaseSensitive(json, "recipient_id");
    cJSON *type = cJSON_GetObjectItemCaseSensitive(json, "transaction_type");
    cJSON *status = cJSON_GetObjectItemCaseSensitive(json, "status");
    cJSON *notes = cJSON_GetObjectItemCaseSensitive(json, "notes");

    if (!cJSON_IsNumber(unit_id) || !cJSON_IsNumber(recip_id) || !cJSON_IsString(type)) {
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Missing required fields: unit_id, recipient_id, transaction_type.\"}");
    }

    sqlite3_stmt *stmt = NULL;
    char sql[] = "INSERT INTO transactions (unit_id, recipient_id, transaction_type, status, notes, completed_at) VALUES (?, ?, ?, ?, ?, ?);";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    // Check if blood unit exists and is available before dispensing!
    char check_sql[] = "SELECT status FROM blood_inventory WHERE unit_id = ?;";
    rc = sqlite3_prepare_v2(db, check_sql, -1, &stmt, NULL);
    if (rc == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, unit_id->valueint);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *unit_status = (const char *)sqlite3_column_text(stmt, 0);
            if (strcmp(type->valuestring, "Dispense") == 0 && strcmp(unit_status, "Available") != 0) {
                sqlite3_finalize(stmt);
                pthread_mutex_unlock(&db_mutex);
                cJSON_Delete(json);
                return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Blood unit is not available in inventory.\"}");
            }
        } else {
            sqlite3_finalize(stmt);
            pthread_mutex_unlock(&db_mutex);
            cJSON_Delete(json);
            return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Blood unit ID does not exist.\"}");
        }
        sqlite3_finalize(stmt);
    }

    // Process Transaction Insert
    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Prep failed.\"}");
    }

    sqlite3_bind_int(stmt, 1, unit_id->valueint);
    sqlite3_bind_int(stmt, 2, recip_id->valueint);
    sqlite3_bind_text(stmt, 3, type->valuestring, -1, SQLITE_STATIC);
    
    const char *status_str = cJSON_IsString(status) ? status->valuestring : "Completed";
    sqlite3_bind_text(stmt, 4, status_str, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 5, cJSON_IsString(notes) ? notes->valuestring : NULL, -1, SQLITE_STATIC);
    
    if (strcmp(status_str, "Completed") == 0) {
        sqlite3_bind_text(stmt, 6, "datetime('now')", -1, SQLITE_STATIC);
    } else {
        sqlite3_bind_null(stmt, 6);
    }

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    
    // Note: The trg_dispense_update trigger will AUTOMATICALLY fire and transition 
    // the blood_inventory table unit status to 'Dispensed' if insertion status is 'Completed' and type is 'Dispense'.
    
    pthread_mutex_unlock(&db_mutex);
    cJSON_Delete(json);

    if (rc == SQLITE_DONE) {
        return send_json_response(connection, MHD_HTTP_CREATED, "{\"success\":true}");
    } else {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Transaction registration failed.\"}");
    }
}

int handle_update_transaction(struct MHD_Connection *connection, int id, const char *json_data) {
    cJSON *json = cJSON_Parse(json_data);
    if (!json) {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Invalid JSON.\"}");
    }

    cJSON *status = cJSON_GetObjectItemCaseSensitive(json, "status");
    if (!cJSON_IsString(status)) {
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Transaction status must be a string.\"}");
    }

    sqlite3_stmt *stmt = NULL;
    char sql[] = "UPDATE transactions SET status = ?, completed_at = CASE WHEN ? = 'Completed' THEN datetime('now') ELSE completed_at END WHERE transaction_id = ?;";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        cJSON_Delete(json);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Statement prep failed.\"}");
    }

    sqlite3_bind_text(stmt, 1, status->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, status->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 3, id);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    
    // Note: The trg_dispense_update trigger will AUTOMATICALLY fire and transition 
    // the blood_inventory table unit status to 'Dispensed' if updated status becomes 'Completed' and type is 'Dispense'.
    
    pthread_mutex_unlock(&db_mutex);
    cJSON_Delete(json);

    if (rc == SQLITE_DONE) {
        return send_json_response(connection, MHD_HTTP_OK, "{\"success\":true}");
    } else {
        return send_json_response(connection, MHD_HTTP_BAD_REQUEST, "{\"error\":\"Update failed.\"}");
    }
}

// ============================================================================
// REAL-TIME POLLING HANDLER
// ============================================================================

int handle_poll_inventory(struct MHD_Connection *connection) {
    sqlite3_stmt *stmt = NULL;
    const char *groups[] = {"A+", "A-", "B+", "B-", "AB+", "AB-", "O+", "O-"};
    int group_counts[8] = {0};
    int low_threshold = 5; // Stock less than 5 units triggers warning

    // 1. Fetch available stock counts
    char sql[] = "SELECT blood_group, COUNT(*) FROM blood_inventory WHERE status = 'Available' GROUP BY blood_group;";
    int rc;

    pthread_mutex_lock(&db_mutex);
    if (db == NULL) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Database disconnected.\"}");
    }

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        pthread_mutex_unlock(&db_mutex);
        return send_json_response(connection, MHD_HTTP_INTERNAL_SERVER_ERROR, "{\"error\":\"Query execution failed.\"}");
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *bg = (const char *)sqlite3_column_text(stmt, 0);
        int count = sqlite3_column_int(stmt, 1);
        for (int i = 0; i < 8; ++i) {
            if (strcmp(bg, groups[i]) == 0) {
                group_counts[i] = count;
                break;
            }
        }
    }

    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);

    // 2. Build response JSON
    cJSON *resp = cJSON_CreateObject();
    
    // Add current timestamp
    char time_str[64];
    time_t now = time(NULL);
    struct tm *t_struct = localtime(&now);
    strftime(time_str, sizeof(time_str), "%Y-%m-%dT%H:%M:%S", t_struct);
    cJSON_AddStringToObject(resp, "timestamp", time_str);

    // Add inventory summary mapping
    cJSON *summary = cJSON_CreateObject();
    for (int i = 0; i < 8; ++i) {
        cJSON_AddNumberToObject(summary, groups[i], group_counts[i]);
    }
    cJSON_AddItemToObject(resp, "summary", summary);

    // Add alerts list for low stock levels
    cJSON *alerts = cJSON_CreateArray();
    for (int i = 0; i < 8; ++i) {
        if (group_counts[i] < low_threshold) {
            cJSON *alert = cJSON_CreateObject();
            cJSON_AddStringToObject(alert, "blood_group", groups[i]);
            char message[64];
            snprintf(message, sizeof(message), "LOW STOCK: Only %d units remaining", group_counts[i]);
            cJSON_AddStringToObject(alert, "message", message);
            cJSON_AddItemToArray(alerts, alert);
        }
    }
    cJSON_AddItemToObject(resp, "alerts", alerts);

    char *json_str = cJSON_PrintUnformatted(resp);
    cJSON_Delete(resp);

    int ret = send_json_response(connection, MHD_HTTP_OK, json_str);
    free(json_str);
    return ret;
}
