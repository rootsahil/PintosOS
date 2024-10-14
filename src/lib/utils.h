#ifndef UTILS
#define UTILS

#define MAX(a, b) ((a) > (b) ? (a) : (b))

// Define a macro that prints only if DEBUG is defined
#ifdef DEBUG
    #define PRINT(fmt, ...) printf("DEBUG: " fmt, __VA_ARGS__)
#else
    #define PRINT(fmt, ...) // Do nothing
#endif



#endif