// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      network.c
//      Purpose :   The network's thread, its requests, and tcp://
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#ifdef _WIN32
//
//      Windows has the same functions, but its own errors, and its own way to close a socket.
//
#define NOGDI                                                                       // (It has an ERROR of its own.)
#include <winsock2.h>
#include <ws2tcpip.h>
#undef errno
#undef EAGAIN
#undef EWOULDBLOCK
#undef EINPROGRESS
#undef ENOTCONN
#define errno           WSAGetLastError()
#define EAGAIN          WSAEWOULDBLOCK
#define EWOULDBLOCK     WSAEWOULDBLOCK
#define EINPROGRESS     WSAEWOULDBLOCK
#define ENOTCONN        WSAENOTCONN
#define MSG_NOSIGNAL    (0)
#define close           closesocket
#else
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#endif
#include "network_module_local.h"
#ifndef RUNTIME
#include "esp_pthread.h"
#endif

#define CONNECTIONS         (20)                                                    // 10 can be open ; the rest are for those
                                                                                    // forgotten, and not closed yet.
#define THREAD_CORE         (1)
#define THREAD_PRIORITY     (2)                                                     // Below the video, sound and USB
#define THREAD_STACK        (10240)                                                 // (https:// needs a lot.)

static struct {
    bool open;
    void *http;                                                                     // NULL if it is tcp:// , and then
    int socket;                                                                     // this
} connections[CONNECTIONS];

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;                            // For the list, done and forgotten
static pthread_cond_t added = PTHREAD_COND_INITIALIZER,finished = PTHREAD_COND_INITIALIZER;
static NETREQUEST *first = NULL,*last = NULL;
static bool isRunning = false;

// *******************************************************************************************
//
//                                          tcp://
//
// *******************************************************************************************

/**
 * @brief      Wait until a socket can be written to (which it can be when it has connected).
 *
 * @return     false if it can't be in time.
 */
static bool _WaitToWrite(int s) {
    fd_set set;
    struct timeval time = { .tv_sec = NET_TIMEOUT / 1000,.tv_usec = (NET_TIMEOUT % 1000) * 1000 };
    FD_ZERO(&set);FD_SET(s,&set);
    return select(s + 1,NULL,&set,NULL,&time) > 0;
}

static void _DontWait(int s) {
    #ifdef _WIN32
    u_long on = 1;
    ioctlsocket(s,FIONBIO,&on);
    #else
    fcntl(s,F_SETFL,fcntl(s,F_GETFL,0) | O_NONBLOCK);
    #endif
}

/**
 * @brief      Connect to tcp://host:port
 *
 * @return     The socket, or an error
 */
static int _TcpOpen(const char *name) {
    char host[256];
    const char *colon = strchr(name + 6,':');
    if (colon == NULL || colon - (name + 6) >= (int)sizeof(host)) return NETERR_PARAMETER;
    memcpy(host,name + 6,colon - (name + 6));host[colon - (name + 6)] = '\0';
    char *end;
    long port = strtol(colon + 1,&end,10);
    if (end == colon + 1 || *end != '\0' || port < 0 || port > 65535) return NETERR_PARAMETER;

    struct addrinfo hints = { .ai_family = AF_INET,.ai_socktype = SOCK_STREAM },*found;
    if (getaddrinfo(host,colon + 1,&hints,&found) != 0) return NETERR_NOTFOUND;
    int s = socket(found->ai_family,found->ai_socktype,found->ai_protocol);
    int error = 0;
    if (s < 0) error = NETERR_OTHER;
    else {
        _DontWait(s);                                                               // Nothing after this waits.
        if (connect(s,found->ai_addr,found->ai_addrlen) != 0) {
            int problem = 0;
            socklen_t size = sizeof(problem);
            if (errno != EINPROGRESS) error = NETERR_NOTFOUND;
            else if (!_WaitToWrite(s) || getsockopt(s,SOL_SOCKET,SO_ERROR,(void *)&problem,&size) != 0 || problem != 0) error = NETERR_OTHER;
        }
        if (error != 0) close(s);
    }
    freeaddrinfo(found);
    return (error != 0) ? error : s;
}

/**
 * @return     How much there was, which may be none, or an error : NETERR_EOF once the other end
 *             has closed.
 */
static int _TcpRead(int s,uint8_t *data,int size) {
    if (size == 0) return 0;
    int count = recv(s,(void *)data,size,0);
    if (count > 0) return count;
    if (count == 0 || errno == ENOTCONN) return NETERR_EOF;
    return (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS) ? 0 : NETERR_OTHER;
}

/**
 * @return     The size, as it writes all of it, or an error
 */
static int _TcpWrite(int s,const uint8_t *data,int size) {
    for (int done = 0;done < size;) {
        int count = send(s,(const void *)(data + done),size - done,MSG_NOSIGNAL);
        if (count > 0) { done += count;continue; }
        if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINPROGRESS) return NETERR_OTHER;
        if (!_WaitToWrite(s)) return NETERR_OTHER;                                  // (The other end isn't taking it.)
    }
    return size;
}

// *******************************************************************************************
//
//                                        The thread
//
// *******************************************************************************************

static int _Open(const char *name) {
    int n = 0,error = 0;
    while (n < CONNECTIONS && connections[n].open) n++;
    if (n == CONNECTIONS) return NETERR_TOOMANY;
    if (!NETWaitReady()) return NETERR_OTHER;
    connections[n].http = NULL;
    if (strncasecmp(name,"tcp://",6) == 0) error = connections[n].socket = _TcpOpen(name);
    else connections[n].http = NETHttpOpen(name,&error);
    if (error < 0) return error;
    connections[n].open = true;
    return n;
}

static void _Close(int n) {
    if (connections[n].http != NULL) NETHttpClose(connections[n].http); else close(connections[n].socket);
    connections[n].open = false;
}

/**
 * @brief      Do a request.
 *
 * @return     Its result
 */
static int _Do(NETREQUEST *r) {
    int n = r->connection;
    if (r->action == NET_OPEN) return _Open((const char *)r->data);
    if (n < 0 || n >= CONNECTIONS || !connections[n].open) return NETERR_PARAMETER;
    void *http = connections[n].http;
    if (r->action == NET_READ) return http != NULL ? NETHttpRead(http,r->data,r->size) : _TcpRead(connections[n].socket,r->data,r->size);
    if (r->action == NET_WRITE) return http != NULL ? NETERR_OTHER : _TcpWrite(connections[n].socket,r->data,r->size);
    _Close(n);
    return 0;
}

static void _Free(NETREQUEST *r) { free(r->data);free(r); }

static void *_Thread(void *unused) {
    pthread_mutex_lock(&lock);
    while (true) {
        while (first == NULL) pthread_cond_wait(&added,&lock);
        NETREQUEST *r = first;
        first = r->next;
        pthread_mutex_unlock(&lock);
        int result = _Do(r);
        pthread_mutex_lock(&lock);
        r->result = result;r->done = true;
        if (r->forgotten) {                                                         // Nobody wants it now.
            if (r->action == NET_OPEN && result >= 0) _Close(result);
            _Free(r);
        }
        pthread_cond_broadcast(&finished);
    }
    return NULL;
}

/**
 * @brief      Start the thread, when it is first needed.
 */
static bool _Start(void) {
    if (isRunning) return true;
    pthread_t thread;
    #ifdef _WIN32
    WSADATA sockets;
    WSAStartup(MAKEWORD(2,2),&sockets);
    #endif
    #ifndef RUNTIME
    esp_pthread_cfg_t config = esp_pthread_get_default_config();
    config.pin_to_core = THREAD_CORE;config.prio = THREAD_PRIORITY;
    config.stack_size = THREAD_STACK;config.thread_name = "network";
    esp_pthread_set_cfg(&config);
    #endif
    isRunning = pthread_create(&thread,NULL,_Thread,NULL) == 0;
    if (isRunning) pthread_detach(thread); else LOG("Can't start the network's thread");
    return isRunning;
}

// *******************************************************************************************
//
//                                         Requests
//
// *******************************************************************************************

/**
 * @brief      Ask for something to be done.
 *
 * @param[in]  action      What
 * @param[in]  connection  Which, except for NET_OPEN
 * @param[in]  data        What to write, or the name to open. It is copied.
 * @param[in]  size        How much there is, or the most to read
 *
 * @return     The request : call NETForget() with it afterwards. NULL if there is no memory.
 */
NETREQUEST *NETAsk(NETACTION action,int connection,const void *data,int size) {
    NETREQUEST *r = calloc(1,sizeof(NETREQUEST));
    if (r == NULL) return NULL;
    r->action = action;r->connection = connection;r->size = size;
    r->data = malloc(size + 1);
    if (r->data == NULL || !_Start()) { _Free(r);return NULL; }
    if (data != NULL) memcpy(r->data,data,size);
    pthread_mutex_lock(&lock);
    if (first == NULL) first = r; else last->next = r;
    last = r;
    pthread_cond_signal(&added);
    pthread_mutex_unlock(&lock);
    return r;
}

bool NETIsDone(NETREQUEST *r) {
    pthread_mutex_lock(&lock);
    bool done = r->done;
    pthread_mutex_unlock(&lock);
    return done;
}

void NETWait(NETREQUEST *r) {
    pthread_mutex_lock(&lock);
    while (!r->done) pthread_cond_wait(&finished,&lock);
    pthread_mutex_unlock(&lock);
}

/**
 * @brief      Finished with a request. If it isn't done yet it still will be, and if it opens
 *             something that is closed again.
 */
void NETForget(NETREQUEST *r) {
    pthread_mutex_lock(&lock);
    r->forgotten = true;
    bool done = r->done;
    pthread_mutex_unlock(&lock);
    if (done) _Free(r);
}
