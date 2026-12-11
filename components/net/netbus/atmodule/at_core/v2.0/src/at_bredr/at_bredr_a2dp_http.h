#ifndef AT_BREDR_A2DP_HTTP_H
#define AT_BREDR_A2DP_HTTP_H

#include <stdint.h>

struct http_parser;
struct http_parser_settings;

struct at_bredr_a2dp_http_callbacks {
    const struct http_parser_settings *parser_settings;
    int (*cancel)(void *user_data);
    void (*complete)(unsigned int status, void *user_data);
};

void *at_bredr_a2dp_http_user_data(struct http_parser *parser);
int at_bredr_a2dp_http_get(const char *url, const char *range, uint32_t timeout,
                           const struct at_bredr_a2dp_http_callbacks *callbacks, void *user_data);

#endif
