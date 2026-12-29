#pragma once

#define SOCKET_DEFAULT_INFO 7919

#ifdef _WIN32

#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdint.h>
using in_addr_t = ULONG;
using socklen_t = int;
using CoopSocket = SOCKET;
#include <cerrno>
#define MSG_DONTWAIT 0

#define SOCKET_RESET_ERROR() WSASetLastError(0)
#define SOCKET_LAST_ERROR WSAGetLastError()
#define SOCKET_EAGAIN EAGAIN
#define SOCKET_EWOULDBLOCK WSAEWOULDBLOCK
#define SOCKET_ECONNRESET WSAECONNRESET

#else

using CoopSocket = int;
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <fcntl.h>
#include <netdb.h>
#include <errno.h>

#define SOCKET_RESET_ERROR() errno = 0
#define SOCKET_LAST_ERROR errno
#define SOCKET_EAGAIN EAGAIN
#define SOCKET_EWOULDBLOCK EWOULDBLOCK
#define SOCKET_ECONNRESET ECONNRESET

#endif

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

uint64_t SocketAddHash(uint64_t info);
CoopSocket SocketInitialize(int aAf, int aType, int aProtocol);
int SocketClose(CoopSocket aSocket);
void SocketSetOptions(CoopSocket aSocket);
void SocketLimitBuffer(CoopSocket aSocket, int64_t* amount);
uint64_t SocketGetInfoBits(CoopSocket aSocket);
