// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      http.c
//      Purpose :   http:// and https:// on the PC.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It uses the system's libcurl. If that wasn't there when it was built, nothing can be opened.
//      As on the board, redirections aren't followed, and only status 200 will do.
//

#include <stdlib.h>
#include <string.h>
#include "network_module_local.h"

#ifdef HAVE_CURL
#include <curl/curl.h>

#define USER_AGENT      "ESP32 HTTP Client/1.0"                                     // What the real one says
#define BUFFER_FULL     (0x20000)                                                   // Stop the server for now, with this much

typedef struct {
    CURL *easy;
    CURLM *multi;
    uint8_t *data;                                                                  // What has come and not been read
    size_t size,start,room;
    bool paused;
    bool finished;                                                                  // There is no more,
    CURLcode result;                                                                // because of this.
} HTTP;

/**
 * @brief      libcurl has some data.
 */
static size_t _Data(char *data,size_t one,size_t count,void *handle) {
    HTTP *h = handle;
    size_t used = h->size - h->start;
    if (used >= BUFFER_FULL) { h->paused = true;return CURL_WRITEFUNC_PAUSE; }
    if (h->start != 0) { memmove(h->data,h->data + h->start,used);h->size = used;h->start = 0; }
    if (used + count > h->room) {
        uint8_t *bigger = realloc(h->data,used + count);
        if (bigger == NULL) return 0;                                               // (Which is an error.)
        h->data = bigger;h->room = used + count;
    }
    memcpy(h->data + used,data,count);h->size += count;
    return count;
}

/**
 * @brief      Let it work, until something has happened or some time has passed.
 */
static void _Work(HTTP *h) {
    int running,left;
    CURLMsg *message;
    if (h->paused && h->size - h->start < BUFFER_FULL) { h->paused = false;curl_easy_pause(h->easy,CURLPAUSE_CONT); }
    curl_multi_perform(h->multi,&running);
    while ((message = curl_multi_info_read(h->multi,&left)) != NULL) {
        if (message->msg == CURLMSG_DONE) { h->finished = true;h->result = message->data.result; }
    }
    if (!h->finished && h->size == h->start) curl_multi_poll(h->multi,NULL,0,100,NULL);
}

/**
 * @brief      Ask for a page, and wait for the answer's headers.
 *
 * @param[in]  url    http:// or https://
 * @param      error  Set if it can't be opened
 *
 * @return     It, or NULL
 */
void *NETHttpOpen(const char *url,int *error) {
    static bool isStarted = false;
    if (!isStarted) { curl_global_init(CURL_GLOBAL_DEFAULT);isStarted = true; }
    *error = NETERR_OTHER;
    HTTP *h = calloc(1,sizeof(HTTP));
    if (h == NULL) return NULL;
    h->easy = curl_easy_init();h->multi = curl_multi_init();
    if (h->easy == NULL || h->multi == NULL) { NETHttpClose(h);return NULL; }
    curl_easy_setopt(h->easy,CURLOPT_URL,url);
    curl_easy_setopt(h->easy,CURLOPT_PROTOCOLS_STR,"http,https");
    curl_easy_setopt(h->easy,CURLOPT_USERAGENT,USER_AGENT);
    curl_easy_setopt(h->easy,CURLOPT_WRITEFUNCTION,_Data);
    curl_easy_setopt(h->easy,CURLOPT_WRITEDATA,h);
    curl_easy_setopt(h->easy,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(h->easy,CURLOPT_CONNECTTIMEOUT_MS,(long)NET_TIMEOUT);
    curl_multi_add_handle(h->multi,h->easy);

    uint32_t start = COMClock();
    while (!h->finished && h->size == 0) {                                          // Until some data comes, or there is none
        _Work(h);
        if (COMClock() - start > NET_TIMEOUT * 2) { NETHttpClose(h);return NULL; }  // (To connect, and to answer)
    }
    long status = 0;
    curl_easy_getinfo(h->easy,CURLINFO_RESPONSE_CODE,&status);
    if (status == 200 && (h->size != 0 || h->result == CURLE_OK)) { *error = 0;return h; }
    if (status == 404) *error = NETERR_NOTFOUND;
    NETHttpClose(h);
    return NULL;
}

/**
 * @brief      Read some of it : all that is asked for, unless it ends or the server is slow.
 *
 * @return     How much, 0 at the end, or an error
 */
int NETHttpRead(void *handle,uint8_t *data,int size) {
    HTTP *h = handle;
    int done = 0;
    uint32_t start = COMClock();
    while (done < size) {
        size_t count = h->size - h->start;
        if (count > (size_t)(size - done)) count = size - done;
        memcpy(data + done,h->data + h->start,count);
        done += count;h->start += count;
        if (count != 0) { start = COMClock();continue; }
        if (h->finished) return (done == 0 && h->result != CURLE_OK) ? NETERR_OTHER : done;
        if (COMClock() - start > NET_TIMEOUT) return (done == 0) ? NETERR_OTHER : done;
        _Work(h);
    }
    return done;
}

void NETHttpClose(void *handle) {
    HTTP *h = handle;
    if (h->multi != NULL && h->easy != NULL) curl_multi_remove_handle(h->multi,h->easy);
    if (h->easy != NULL) curl_easy_cleanup(h->easy);
    if (h->multi != NULL) curl_multi_cleanup(h->multi);
    free(h->data);free(h);
}

#else

void *NETHttpOpen(const char *url,int *error) { *error = NETERR_OTHER;return NULL; }
int NETHttpRead(void *handle,uint8_t *data,int size) { return NETERR_OTHER; }
void NETHttpClose(void *handle) {}

#endif
