#include "server.h"
#include "router.h"
#include <microhttpd.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

static struct MHD_Daemon *daemon_handle = NULL;

/**
 * @brief Main connection handler for libmicrohttpd.
 * Routes all incoming requests directly to the master router.
 */
static enum MHD_Result access_handler_callback(void *cls,
                                               struct MHD_Connection *connection,
                                               const char *url,
                                               const char *method,
                                               const char *version,
                                               const char *upload_data,
                                               size_t *upload_data_size,
                                               void **con_cls) {
    return handle_request(cls, connection, url, method, version, upload_data, upload_data_size, con_cls);
}

int start_server(unsigned short port) {
    if (daemon_handle != NULL) {
        fprintf(stderr, "Server is already running.\n");
        return -1;
    }

    // Start MHD daemon
    daemon_handle = MHD_start_daemon(
        MHD_USE_SELECT_INTERNALLY | MHD_USE_DEBUG,
        port,
        NULL, NULL, // No connection filter
        &access_handler_callback, NULL, // Access handler & custom arg
        MHD_OPTION_END
    );

    if (!daemon_handle) {
        fprintf(stderr, "Error: Failed to start libmicrohttpd daemon on port %d.\n", port);
        return -1;
    }

    printf("Server successfully started on port %d\n", port);
    return 0;
}

void stop_server(void) {
    if (daemon_handle != NULL) {
        MHD_stop_daemon(daemon_handle);
        daemon_handle = NULL;
        printf("Server stopped.\n");
    }
}
