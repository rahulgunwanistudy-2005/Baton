#include <math.h>
#include <string.h>

#include "check.h"
#include "json.h"

int main(void)
{
    char buf[128];
    struct json j = {.buf = buf, .cap = sizeof(buf)};

    json_open(&j, NULL, '{');
    json_string(&j, "s", "a\"\\\n");
    json_number(&j, "nan", NAN);
    json_open(&j, "list", '[');
    json_uint(&j, NULL, 1);
    json_uint(&j, NULL, 2);
    json_close(&j, ']');
    json_close(&j, '}');
    CHECK(!j.overflow);
    CHECK(strcmp(buf, "{\"s\":\"a\\\"\\\\\\u000a\",\"nan\":null,\"list\":[1,2]}") == 0);

    struct json small = {.buf = buf, .cap = 8};
    json_string(&small, "key", "far too long");
    CHECK(small.overflow);
    return 0;
}
