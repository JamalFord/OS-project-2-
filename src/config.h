#ifndef CONFIG_H
#define CONFIG_H
#include <stdbool.h>
typedef struct {
    int seed, jobs, producers, consumers, capacity, delay_ms;
} Config;
bool read_config(const char *path, Config *out);
bool parse_int(const char *text, int *value);
#endif
