// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      serial.c
//      Purpose :   The serial link, on the PC : the terminal the runtime was started from,
//                  or (-control) a TCP port.
//      Date :      10th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Sent bytes go to stdout, as the log does. Received bytes are read from stdin without
//      waiting ; the terminal is left as it is, so it passes a line at a time, when Enter is
//      pressed, and echoes what is typed.
//
//      With -control, the link is a TCP port on this computer (127.0.0.1:6565) instead, so
//      a program (source/scripts/control.py) can use it as it does the board's USB-C
//      port. One connection at a time; the log stays on stdout, separate.
//
//      With -uart, the UART is a TCP port too (127.0.0.1:6511) : on the board it is
//      the UEXT connector's serial lines. Without it, what the UART sends is lost, and it
//      receives nothing.
//
// *******************************************************************************************
// *******************************************************************************************

#include <runtime.h>

#ifdef _WIN32
#include <winsock2.h>
#include <conio.h>
typedef SOCKET SOCKETHANDLE;
#define NOSOCKET    INVALID_SOCKET
#define CLOSESOCKET closesocket
#else
#include <poll.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
typedef int SOCKETHANDLE;
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS  MSG_NOSIGNAL
#endif
#define NOSOCKET    (-1)
#define CLOSESOCKET close
#endif

//
//      A TCP link : listening on a port of this computer, with one connection at a time.
//
typedef struct _link {
    SOCKETHANDLE listener,client;
} LINK;

#ifndef SEND_FLAGS
#define SEND_FLAGS  0
#endif

static LINK control = { NOSOCKET,NOSOCKET };                                        // -control : the serial link
static LINK uart = { NOSOCKET,NOSOCKET };                                           // -uart : the UART

static void _NonBlocking(SOCKETHANDLE s) {
    #ifdef _WIN32
    u_long on = 1;ioctlsocket(s,FIONBIO,&on);
    #else
    fcntl(s,F_SETFL,fcntl(s,F_GETFL,0) | O_NONBLOCK);
    #endif
}

static bool _Listen(LINK *link,int port) {
    #ifdef _WIN32
    static bool started = false;
    WSADATA wsa;
    if (!started && WSAStartup(MAKEWORD(2,2),&wsa) != 0) return false;
    started = true;
    #endif
    link->listener = socket(AF_INET,SOCK_STREAM,0);
    if (link->listener == NOSOCKET) return false;
    int on = 1;
    setsockopt(link->listener,SOL_SOCKET,SO_REUSEADDR,(const char *)&on,sizeof(on));
    struct sockaddr_in address;
    memset(&address,0,sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);                               // This computer only.
    if (bind(link->listener,(struct sockaddr *)&address,sizeof(address)) != 0 || listen(link->listener,1) != 0) {
        CLOSESOCKET(link->listener);link->listener = NOSOCKET;
        return false;
    }
    _NonBlocking(link->listener);
    return true;
}

//
//      Take a waiting connection, if there is none.
//
static void _Accept(LINK *link) {
    if (link->listener == NOSOCKET || link->client != NOSOCKET) return;
    SOCKETHANDLE s = accept(link->listener,NULL,NULL);
    if (s == NOSOCKET) return;
    _NonBlocking(s);
    int on = 1;
    setsockopt(s,IPPROTO_TCP,TCP_NODELAY,(const char *)&on,sizeof(on));
    link->client = s;
}

static void _Drop(LINK *link) {
    CLOSESOCKET(link->client);link->client = NOSOCKET;
}

//
//      Send what can be sent now : how many were.
//
static int _Send(LINK *link,const uint8_t *data,int count) {
    _Accept(link);
    if (link->client == NOSOCKET) return 0;
    int sent = send(link->client,(const char *)data,count,SEND_FLAGS);              // (Not SIGPIPE if it has gone.)
    if (sent > 0) return sent;
    #ifdef _WIN32
    if (WSAGetLastError() != WSAEWOULDBLOCK) _Drop(link);
    #else
    if (sent == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) _Drop(link);        // (Gone : not just full.)
    #endif
    return 0;
}

//
//      The next byte received, or -1.
//
static int _Receive(LINK *link) {
    _Accept(link);
    if (link->client == NOSOCKET) return -1;
    uint8_t byte;
    int n = recv(link->client,(char *)&byte,1,0);
    if (n == 1) return byte;
    if (n == 0) _Drop(link);                                                        // Closed by the other end.
    #ifdef _WIN32
    else if (WSAGetLastError() != WSAEWOULDBLOCK) _Drop(link);
    #else
    else if (errno != EAGAIN && errno != EWOULDBLOCK) _Drop(link);
    #endif
    return -1;
}

/**
 * @brief      Make the serial link a TCP port on this computer (-control).
 *
 * @param[in]  port  The port
 *
 * @return     true if it is listening.
 */
bool SERListen(int port) {
    if (!_Listen(&control,port)) return false;
    printf("Control link on 127.0.0.1:%d\n",port);
    return true;
}

/**
 * @brief      Connect the UART to a TCP port on this computer (-uart).
 *
 * @param[in]  port  The port
 *
 * @return     true if it is listening.
 */
bool SERListenUart(int port) {
    if (!_Listen(&uart,port)) return false;
    printf("UART on 127.0.0.1:%d\n",port);
    return true;
}

/**
 * @brief      Send bytes, waiting for room (up to a second).
 *
 * @param[in]  data   The bytes
 * @param[in]  count  How many
 */
void COMSerialWriteBlock(const uint8_t *data,int count) {
    if (control.listener == NOSOCKET) {
        fwrite(data,1,count,stdout);fflush(stdout);
        return;
    }
    uint32_t start = COMClock();
    _Accept(&control);
    while (count > 0 && control.client != NOSOCKET && COMClock() - start < 1000) {
        int sent = _Send(&control,data,count);
        if (sent > 0) { data += sent;count -= sent; } else SDL_Delay(1);            // (Full : wait for room.)
    }
}

/**
 * @brief      Send a byte.
 *
 * @param[in]  byte  The byte.
 */
void COMSerialWrite(uint8_t byte) {
    COMSerialWriteBlock(&byte,1);
}

/**
 * @return     The next byte received, or -1 if there is none.
 */
int COMSerialRead(void) {
    if (control.listener != NOSOCKET) return _Receive(&control);
#ifdef _WIN32
    return _kbhit() ? (int)(uint8_t)_getch() : -1;
#else
    struct pollfd input = { .fd = 0, .events = POLLIN };
    if (poll(&input,1,0) <= 0 || !(input.revents & POLLIN)) return -1;
    uint8_t byte;
    return (read(0,&byte,1) == 1) ? (int)byte : -1;
#endif
}

/**
 * @brief      The UART's speed and format : nothing to set on a TCP port.
 */
void COMUartSetup(int baud,int dataBits,int parity) {
}

/**
 * @brief      Send a byte on the UART (if anything is connected : else it is lost, as on
 *             a wire with nothing on the end).
 *
 * @return     false if there is no room for it.
 */
bool COMUartWrite(uint8_t byte) {
    if (uart.listener == NOSOCKET) return true;
    _Accept(&uart);
    if (uart.client == NOSOCKET) return true;
    return _Send(&uart,&byte,1) == 1;
}

/**
 * @return     The next byte received on the UART, or -1.
 */
int COMUartRead(void) {
    return (uart.listener == NOSOCKET) ? -1 : _Receive(&uart);
}

/**
 * @brief      The log on or off : on the PC it is always on, as it is not on the link.
 */
void COMSetLogging(bool on) {
}
