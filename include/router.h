#ifndef ROUTER_H
#define ROUTER_H

#include <microhttpd.h>

/**
 * @brief Master router callback that intercepts all incoming HTTP requests.
 * Parses the URL path, checks headers, enforces auth, parses POST data, and routes.
 */
int handle_request(void *cls,
                   struct MHD_Connection *connection,
                   const char *url,
                   const char *method,
                   const char *version,
                   const char *upload_data,
                   size_t *upload_data_size,
                   void **con_cls);

#endif /* ROUTER_H */
