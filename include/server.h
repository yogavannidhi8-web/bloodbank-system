#ifndef SERVER_H
#define SERVER_H

/**
 * @brief Starts the libmicrohttpd web server on the specified port.
 * 
 * @param port The port to bind and listen on.
 * @return int 0 on success, non-zero on error.
 */
int start_server(unsigned short port);

/**
 * @brief Stops the running libmicrohttpd web server and cleans up resources.
 */
void stop_server(void);

#endif /* SERVER_H */
