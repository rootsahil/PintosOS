#ifndef UTILS
#define UTILS

#define MAX(a, b) ((a) > (b) ? (a) : (b))

// Define a macro that prints only if DEBUG is defined

#ifdef DEBUG
    // Macro with variable arguments
    #define PRINT(fmt, ...) \
        do { \
            printf("DEBUG: " fmt "\n", ##__VA_ARGS__); \
        } while (0)
#else
    // Do nothing if DEBUG is not defined
    #define PRINT(fmt, ...) do {} while (0)
#endif




#endif