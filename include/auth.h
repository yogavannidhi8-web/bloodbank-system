#ifndef AUTH_H
#define AUTH_H

#define TOKEN_LEN 64
#define SALT_LEN 16

/**
 * @brief Utility to hash a password with a cryptographic salt using SHA-256.
 * 
 * @param password The plain text password.
 * @param salt The hexadecimal salt string.
 * @param hash_dest Buffer of at least 65 bytes where the hex hash will be stored.
 */
void auth_hash_password(const char *password, const char *salt, char *hash_dest);

/**
 * @brief Checks the credentials against the database and creates a session if correct.
 * 
 * @param username The input username.
 * @param password The input plain text password.
 * @param token_dest Buffer of at least 65 bytes to store the generated session token.
 * @return int 0 on success, -1 on invalid credentials, -2 on database error.
 */
int auth_login(const char *username, const char *password, char *token_dest);

/**
 * @brief Registers a logout event and destroys the session token.
 * 
 * @param token The session token to invalidate.
 */
void auth_logout(const char *token);

/**
 * @brief Validates a session token and returns the corresponding username.
 * 
 * @param token The session token to validate.
 * @param username_dest Buffer to store the validated user's username.
 * @return int 0 if token is active and valid, -1 if invalid or expired.
 */
int auth_validate_token(const char *token, char *username_dest);

/**
 * @brief Seeds a default admin account (admin / admin123) if no admin accounts exist.
 * 
 * @return int 0 on success (or if already seeded), -1 on database error.
 */
int auth_seed_default_admin(void);

#endif /* AUTH_H */
