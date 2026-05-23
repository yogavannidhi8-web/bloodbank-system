#include "router.h"
#include "handlers.h"
#include "auth.h"
#include "utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Struct to buffer request body for POST/PUT requests
typedef struct {
    char *buffer;
    size_t size;
} RequestBuffer;

/**
 * @brief Helper to free the request buffer.
 */
static void free_request_buffer(RequestBuffer *rb) {
    if (rb) {
        free(rb->buffer);
        free(rb);
    }
}

int handle_request(void *cls,
                   struct MHD_Connection *connection,
                   const char *url,
                   const char *method,
                   const char *version,
                   const char *upload_data,
                   size_t *upload_data_size,
                   void **con_cls) {
    (void)cls;
    (void)version;

    // 1. Handle CORS Preflight OPTIONS requests
    if (strcmp(method, "OPTIONS") == 0) {
        struct MHD_Response *response = MHD_create_response_from_buffer(0, "", MHD_RESPMEM_PERSISTENT);
        MHD_add_response_header(response, "Access-Control-Allow-Origin", "*");
        MHD_add_response_header(response, "Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
        MHD_add_response_header(response, "Access-Control-Allow-Headers", "Content-Type, Authorization");
        int ret = MHD_queue_response(connection, MHD_HTTP_NO_CONTENT, response);
        MHD_destroy_response(response);
        return ret;
    }

    // 2. Handle Static Files & Web Pages (non-/api routes)
    if (strncmp(url, "/api/", 5) != 0) {
        // Direct non-API calls to static file serving
        return serve_static_file(connection, url);
    }

    // 3. Route API Endpoints
    // Extract Authorization Token (except for /api/auth/login)
    char auth_token[TOKEN_LEN + 1] = {0};
    int is_authenticated = 0;

    if (strcmp(url, "/api/auth/login") != 0) {
        const char *auth_header = MHD_lookup_connection_value(connection, MHD_HEADER_KIND, "Authorization");
        if (auth_header && strncmp(auth_header, "Bearer ", 7) == 0) {
            strncpy(auth_token, auth_header + 7, TOKEN_LEN);
            auth_token[TOKEN_LEN] = '\0';
            
            char dummy_user[64];
            if (auth_validate_token(auth_token, dummy_user) == 0) {
                is_authenticated = 1;
            }
        }

        if (!is_authenticated) {
            const char *err_json = "{\"error\":\"Unauthorized. Invalid or missing session token.\"}";
            return send_json_response(connection, MHD_HTTP_UNAUTHORIZED, err_json);
        }
    }

    // 4. Handle POST/PUT Body Buffering
    if (strcmp(method, "POST") == 0 || strcmp(method, "PUT") == 0) {
        // First call: Initialize buffer
        if (*con_cls == NULL) {
            RequestBuffer *rb = calloc(1, sizeof(RequestBuffer));
            if (!rb) return MHD_NO;
            *con_cls = rb;
            return MHD_YES;
        }

        RequestBuffer *rb = (RequestBuffer *)*con_cls;

        // Middle calls: Append upload data
        if (*upload_data_size > 0) {
            char *new_buf = realloc(rb->buffer, rb->size + *upload_data_size + 1);
            if (!new_buf) {
                free_request_buffer(rb);
                return MHD_NO;
            }
            rb->buffer = new_buf;
            memcpy(rb->buffer + rb->size, upload_data, *upload_data_size);
            rb->size += *upload_data_size;
            rb->buffer[rb->size] = '\0';
            
            *upload_data_size = 0; // Signify data consumed
            return MHD_YES;
        }

        // Final call: Body fully assembled, proceed to route handler
        const char *json_body = rb->buffer ? rb->buffer : "";
        int ret = MHD_NO;

        // Route POST/PUT endpoints
        if (strcmp(url, "/api/auth/login") == 0) {
            ret = handle_login(connection, json_body);
        } else if (strcmp(url, "/api/donors") == 0 && strcmp(method, "POST") == 0) {
            ret = handle_create_donor(connection, json_body);
        } else if (strncmp(url, "/api/donors/", 12) == 0 && strcmp(method, "PUT") == 0) {
            int id = atoi(url + 12);
            ret = handle_update_donor(connection, id, json_body);
        } else if (strcmp(url, "/api/recipients") == 0 && strcmp(method, "POST") == 0) {
            ret = handle_create_recipient(connection, json_body);
        } else if (strncmp(url, "/api/recipients/", 16) == 0 && strcmp(method, "PUT") == 0) {
            int id = atoi(url + 16);
            ret = handle_update_recipient(connection, id, json_body);
        } else if (strcmp(url, "/api/inventory") == 0 && strcmp(method, "POST") == 0) {
            ret = handle_add_unit(connection, json_body);
        } else if (strncmp(url, "/api/inventory/", 15) == 0 && strcmp(method, "PUT") == 0) {
            int id = atoi(url + 15);
            ret = handle_update_unit(connection, id, json_body);
        } else if (strcmp(url, "/api/transactions") == 0 && strcmp(method, "POST") == 0) {
            ret = handle_create_transaction(connection, json_body);
        } else if (strncmp(url, "/api/transactions/", 18) == 0 && strcmp(method, "PUT") == 0) {
            int id = atoi(url + 18);
            ret = handle_update_transaction(connection, id, json_body);
        } else {
            ret = send_json_response(connection, MHD_HTTP_NOT_FOUND, "{\"error\":\"API route not found or invalid method.\"}");
        }

        free_request_buffer(rb);
        *con_cls = NULL;
        return ret;
    }

    // 5. Route GET & DELETE Endpoints
    if (strcmp(method, "POST") == 0 && strcmp(url, "/api/auth/logout") == 0) {
        return handle_logout(connection, auth_token);
    }
    
    // Fallback: If logout is sent via POST (custom non-body POST)
    if (strcmp(url, "/api/auth/logout") == 0) {
        return handle_logout(connection, auth_token);
    }

    if (strcmp(method, "GET") == 0) {
        if (strcmp(url, "/api/donors") == 0) {
            return handle_get_donors(connection);
        } else if (strcmp(url, "/api/recipients") == 0) {
            return handle_get_recipients(connection);
        } else if (strcmp(url, "/api/inventory") == 0) {
            return handle_get_inventory(connection);
        } else if (strcmp(url, "/api/inventory/summary") == 0) {
            return handle_inventory_summary(connection);
        } else if (strcmp(url, "/api/transactions") == 0) {
            return handle_get_transactions(connection);
        } else if (strcmp(url, "/api/poll/inventory") == 0) {
            return handle_poll_inventory(connection);
        }
    }

    if (strcmp(method, "DELETE") == 0) {
        if (strncmp(url, "/api/donors/", 12) == 0) {
            int id = atoi(url + 12);
            return handle_delete_donor(connection, id);
        } else if (strncmp(url, "/api/recipients/", 16) == 0) {
            int id = atoi(url + 16);
            return handle_delete_recipient(connection, id);
        }
    }

    return send_json_response(connection, MHD_HTTP_NOT_FOUND, "{\"error\":\"API Endpoint not found.\"}");
}
