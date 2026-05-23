#ifndef HANDLERS_H
#define HANDLERS_H

#include <microhttpd.h>

// --- Static File Server ---
int serve_static_file(struct MHD_Connection *connection, const char *url);

// --- Auth Endpoints ---
int handle_login(struct MHD_Connection *connection, const char *json_data);
int handle_logout(struct MHD_Connection *connection, const char *token);

// --- Donors Endpoints ---
int handle_get_donors(struct MHD_Connection *connection);
int handle_create_donor(struct MHD_Connection *connection, const char *json_data);
int handle_update_donor(struct MHD_Connection *connection, int id, const char *json_data);
int handle_delete_donor(struct MHD_Connection *connection, int id);

// --- Recipients Endpoints ---
int handle_get_recipients(struct MHD_Connection *connection);
int handle_create_recipient(struct MHD_Connection *connection, const char *json_data);
int handle_update_recipient(struct MHD_Connection *connection, int id, const char *json_data);
int handle_delete_recipient(struct MHD_Connection *connection, int id);

// --- Inventory Endpoints ---
int handle_get_inventory(struct MHD_Connection *connection);
int handle_add_unit(struct MHD_Connection *connection, const char *json_data);
int handle_update_unit(struct MHD_Connection *connection, int id, const char *json_data);
int handle_inventory_summary(struct MHD_Connection *connection);

// --- Transactions Endpoints ---
int handle_get_transactions(struct MHD_Connection *connection);
int handle_create_transaction(struct MHD_Connection *connection, const char *json_data);
int handle_update_transaction(struct MHD_Connection *connection, int id, const char *json_data);

// --- Polling Endpoint ---
int handle_poll_inventory(struct MHD_Connection *connection);

#endif /* HANDLERS_H */
