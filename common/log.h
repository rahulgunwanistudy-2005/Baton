#ifndef BATON_COMMON_LOG_H
#define BATON_COMMON_LOG_H

#include <stdio.h>

#define LOG(...)                                                                               \
    do {                                                                                       \
        fprintf(stderr, "[%s] ", BATON_COMPONENT);                                             \
        fprintf(stderr, __VA_ARGS__);                                                          \
        fputc('\n', stderr);                                                                   \
    } while (0)

#endif
