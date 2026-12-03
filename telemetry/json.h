/* Minimal JSON writer into a fixed buffer. Commas are inserted automatically. */
#ifndef BATON_TELEMETRY_JSON_H
#define BATON_TELEMETRY_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct json {
    char *buf;
    size_t cap, len;
    bool overflow;
    bool need_comma;
};

/* A NULL key writes an array element. */
void json_open(struct json *j, const char *key, char bracket);
void json_close(struct json *j, char bracket);
void json_string(struct json *j, const char *key, const char *value);
void json_number(struct json *j, const char *key, double value);
void json_uint(struct json *j, const char *key, uint64_t value);
void json_raw(struct json *j, const char *text);

#endif
