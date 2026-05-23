#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include "server.h"
#include "database.h"
#include "auth.h"


#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

// Volatile variable to control the server running loop
static volatile sig_atomic_t keep_running = 1;

/**
 * @brief Signal handler to stop the main loop gracefully when Ctrl+C or kill signal is received.
 */
static void handle_signal(int sig) {
    (void)sig;
    keep_running = 0;
}

int main(void) {
    // Register signal handlers for clean termination
    signal(SIGINT, handle_signal);
    signal(SIGTERM, handle_signal);

    printf("==================================================\n");
    printf("Hospital Blood Bank Automation System\n");
    printf("==================================================\n");
    printf("Initializing C Backend and Database Layer...\n");

    // 1. Initialize SQLite Database
    if (db_init("data/bloodbank.db") != 0) {
        fprintf(stderr, "Critical Error: Failed to initialize SQLite database.\n");
        return EXIT_FAILURE;
    }

    // Seed default admin account if not already seeded
    if (auth_seed_default_admin() != 0) {
        fprintf(stderr, "Warning: Failed to seed default admin.\n");
    }


    // Print initial table row counts to verify tables exist
    int admin_count = db_get_row_count("admins");
    int donor_count = db_get_row_count("donors");
    int recipient_count = db_get_row_count("recipients");
    int inventory_count = db_get_row_count("blood_inventory");
    int transaction_count = db_get_row_count("transactions");

    printf("\n--- Database Verification ---\n");
    printf("Admins: %d\n", admin_count);
    printf("Donors: %d\n", donor_count);
    printf("Recipients: %d\n", recipient_count);
    printf("Blood Units in Inventory: %d\n", inventory_count);
    printf("Transactions logged: %d\n", transaction_count);
    printf("-----------------------------\n\n");

    // 2. Start the Server on port 8888
    if (start_server(8888) != 0) {
        fprintf(stderr, "Critical Error: Failed to start the web server.\n");
        db_close();
        return EXIT_FAILURE;
    }

    printf("Server is online at http://localhost:8888\n");
    printf("Press Ctrl+C to stop the server...\n");

    // Main execution loop
    while (keep_running) {
#ifdef _WIN32
        Sleep(100); // Windows sleep in milliseconds
#else
        usleep(100000); // Unix sleep in microseconds (100ms)
#endif
    }

    printf("\nReceived shutdown signal. Stopping server...\n");
    stop_server();
    
    printf("Closing Database...\n");
    db_close();
    
    printf("Clean shutdown completed. Goodbye!\n");
    printf("==================================================\n");

    return EXIT_SUCCESS;
}
