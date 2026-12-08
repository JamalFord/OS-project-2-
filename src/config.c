#define _POSIX_C_SOURCE 200809L
#include "config.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool parse_int(const char *text, int *value)
{
    char *end;
    if (!*text || isspace((unsigned char)*text)) return false;
    errno = 0;
    long n = strtol(text, &end, 10);
    if (errno || *end || n < INT_MIN || n > INT_MAX) return false;
    *value = (int)n;
    return true;
}

static char *trim(char *s)
{
    while (isspace((unsigned char)*s)) s++;
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) end--;
    *end = 0;
    return s;
}

bool read_config(const char *path, Config *out)
{
    FILE *file = fopen(path, "r");
    if (!file) { perror(path); return false; }
    struct { const char *name; int low, high; int *dest; } keys[] = {
        {"seed",0,9999,&out->seed}, {"jobs",0,10000,&out->jobs},
        {"producers",1,8,&out->producers}, {"consumers",1,8,&out->consumers},
        {"capacity",1,64,&out->capacity}, {"delay_ms",0,10,&out->delay_ms}
    };
    bool seen[6] = {false}, ok = true;
    char *line = NULL;
    size_t size = 0;
    ssize_t len;
    int row = 0;
    while ((len = getline(&line, &size, file)) >= 0) {
        row++;
        if (memchr(line, 0, (size_t)len)) { ok = false; break; }
        char *key = trim(line);
        if (!*key || *key == '#') continue;
        char *eq = strchr(key, '=');
        if (!eq) { ok = false; break; }
        *eq++ = 0;
        key = trim(key);
        int i = 0, n;
        while (i < 6 && strcmp(keys[i].name, key)) i++;
        if (i == 6 || seen[i] || !parse_int(trim(eq), &n) ||
            n < keys[i].low || n > keys[i].high) { ok = false; break; }
        seen[i] = true;
        *keys[i].dest = n;
    }
    if (!ok) fprintf(stderr, "%s line %d: invalid, duplicate or unknown setting\n", path, row);
    if (ferror(file)) { perror(path); ok = false; }
    for (int i = 0; ok && i < 6; i++) {
        if (!seen[i]) { fprintf(stderr, "%s: missing %s\n", path, keys[i].name); ok = false; }
    }
    free(line);
    if (fclose(file)) { perror(path); return false; }
    return ok;
}
