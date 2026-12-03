#include "json.h"

#include <inttypes.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>

__attribute__((format(printf, 2, 3))) static void put(struct json *j, const char *format, ...)
{
    va_list args;

    va_start(args, format);
    const int n = vsnprintf(j->buf + j->len, j->cap - j->len, format, args);
    va_end(args);
    if (n < 0 || (size_t)n >= j->cap - j->len) {
        j->overflow = true;
    } else {
        j->len += (size_t)n;
    }
}

static void put_key(struct json *j, const char *key)
{
    if (j->need_comma) {
        put(j, ",");
    }
    if (key != NULL) {
        put(j, "\"%s\":", key);
    }
    j->need_comma = true;
}

void json_open(struct json *j, const char *key, char bracket)
{
    put_key(j, key);
    put(j, "%c", bracket);
    j->need_comma = false;
}

void json_close(struct json *j, char bracket)
{
    put(j, "%c", bracket);
    j->need_comma = true;
}

void json_string(struct json *j, const char *key, const char *value)
{
    put_key(j, key);
    put(j, "\"");
    for (const unsigned char *p = (const unsigned char *)value; *p != '\0'; p++) {
        if (*p == '"' || *p == '\\') {
            put(j, "\\%c", *p);
        } else if (*p < 0x20 || *p >= 0x7f) {
            put(j, "\\u%04x", *p);
        } else {
            put(j, "%c", *p);
        }
    }
    put(j, "\"");
}

void json_number(struct json *j, const char *key, double value)
{
    put_key(j, key);
    if (isfinite(value)) {
        put(j, "%.5f", value);
    } else {
        put(j, "null");
    }
}

void json_uint(struct json *j, const char *key, uint64_t value)
{
    put_key(j, key);
    put(j, "%" PRIu64, value);
}

void json_raw(struct json *j, const char *text)
{
    put(j, "%s", text);
}
