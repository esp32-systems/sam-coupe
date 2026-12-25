// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      http.c
//      Purpose :   http:// and https:// on the board.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It uses ESP-IDF's client, and the certificates that come with it. Redirections aren't
//      followed, and only status 200 will do, as on the real one.
//

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "network_module_local.h"

/**
 * @brief      Ask for a page, and wait for the answer's headers.
 *
 * @param[in]  url    http:// or https://
 * @param      error  Set if it can't be opened
 *
 * @return     It, or NULL
 */
void *NETHttpOpen(const char *url,int *error) {
    esp_http_client_config_t config = { .url = url,.timeout_ms = NET_TIMEOUT,.crt_bundle_attach = esp_crt_bundle_attach };
    *error = NETERR_OTHER;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) return NULL;
    if (esp_http_client_open(client,0) == ESP_OK && esp_http_client_fetch_headers(client) >= 0) {
        int status = esp_http_client_get_status_code(client);
        if (status == 200) { *error = 0;return client; }
        if (status == 404) *error = NETERR_NOTFOUND;
    }
    NETHttpClose(client);
    return NULL;
}

/**
 * @return     How much was read, 0 at the end, or an error
 */
int NETHttpRead(void *handle,uint8_t *data,int size) {
    int count = esp_http_client_read(handle,(char *)data,size);
    return (count < 0) ? NETERR_OTHER : count;
}

void NETHttpClose(void *handle) {
    esp_http_client_close(handle);
    esp_http_client_cleanup(handle);
}
