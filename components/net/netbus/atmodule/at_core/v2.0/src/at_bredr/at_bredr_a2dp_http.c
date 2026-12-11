#include "at_bredr_a2dp_http.h"

/* The SDK HTTP and Bluetooth headers define different K_FOREVER and K_MSEC. */
#include "https_client.h"

struct a2dp_http_context {
    const struct at_bredr_a2dp_http_callbacks *callbacks;
    void *user_data;
};

void *at_bredr_a2dp_http_user_data(struct http_parser *parser)
{
    struct http_request *request = CONTAINER_OF(parser, struct http_request, internal.parser);
    const struct a2dp_http_context *context = request->internal.user_data;
    return context->user_data;
}

static int a2dp_http_cancel(void *user_data)
{
    const struct a2dp_http_context *context = user_data;
    return context->callbacks->cancel(context->user_data);
}

static void a2dp_http_response(struct http_response *response, enum http_final_call final, void *user_data)
{
    const struct a2dp_http_context *context = user_data;
    if (final == HTTP_DATA_FINAL) {
        context->callbacks->complete(response->http_status_code, context->user_data);
    }
}

int at_bredr_a2dp_http_get(const char *url, const char *range, uint32_t timeout,
                           const struct at_bredr_a2dp_http_callbacks *callbacks, void *user_data)
{
    const char *headers[] = { range, NULL };
    struct a2dp_http_context context = { callbacks, user_data };
    const struct https_client_request request = {
        .method = HTTP_GET,
        .protocol = "HTTP/1.1",
        .url = url,
        .http_cb = callbacks->parser_settings,
        .response = a2dp_http_response,
        .cancel = a2dp_http_cancel,
        .optional_headers = range ? headers : NULL,
    };

    return https_client_request(&request, timeout, &context);
}
