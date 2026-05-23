#ifndef UTILS_H
#define UTILS_H

#include <microhttpd.h>
#include <stddef.h>

/**
 * @brief Computes the SHA-256 hash of a string and returns it as a 64-character hex string.
 * 
 * @param input Null-terminated string to hash.
 * @param output Buffer of at least 65 bytes where the hex hash will be stored.
 */
void sha256_hash(const char *input, char *output);

/**
 * @brief Generates a cryptographically strong random salt string.
 * 
 * @param output Buffer where the salt string will be stored.
 * @param length Desired length of the salt (excluding null terminator).
 */
void generate_salt(char *output, int length);

/**
 * @brief Generates a random hex-based session token.
 * 
 * @param output Buffer where the token will be stored.
 * @param length Desired length of the token (excluding null terminator).
 */
void generate_token(char *output, int length);

/**
 * @brief Sends a JSON HTTP response via libmicrohttpd.
 * 
 * @param connection The MHD connection.
 * @param status_code HTTP status code (e.g. 200, 401).
 * @param json_str JSON body content.
 * @return int MHD result code.
 */
int send_json_response(struct MHD_Connection *connection, int status_code, const char *json_str);

/**
 * @brief Extracts a query parameter from an MHD connection.
 * 
 * @param connection The MHD connection.
 * @param key The key to search for.
 * @param dest Destination buffer to store the value.
 * @param max_len Maximum length of destination buffer.
 * @return int 0 if found, -1 if not found.
 */
int get_query_param(struct MHD_Connection *connection, const char *key, char *dest, size_t max_len);

#endif /* UTILS_H */
