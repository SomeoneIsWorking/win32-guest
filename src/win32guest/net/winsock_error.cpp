#include "win32guest/net/winsock_error.hpp"

#include "win32guest/abi/win32_errors.hpp"

#include <netdb.h>

#include <cerrno>

namespace win32guest::net {

std::uint32_t winsock_error(int host_errno) {
  switch (host_errno) {
  case EINTR:
    return kWsaEIntr;
  case EBADF:
    return kWsaEBadf;
  case EACCES:
  case EPERM:
    return kWsaEAcces;
  case EFAULT:
    return kWsaEFault;
  case EINVAL:
    return kWsaEInval;
  case EMFILE:
  case ENFILE:
    return kWsaEMfile;
  case EAGAIN:
  case EINPROGRESS: // a non-blocking connect under way, which Winsock reports as WSAEWOULDBLOCK
    return kWsaEWouldBlock;
  case EALREADY:
    return kWsaEAlready;
  case ENOTSOCK:
    return kWsaENotSock;
  case EDESTADDRREQ:
    return kWsaEDestAddrReq;
  case EMSGSIZE:
    return kWsaEMsgSize;
  case EPROTOTYPE:
    return kWsaEProtoType;
  case ENOPROTOOPT:
    return kWsaENoProtoOpt;
  case EPROTONOSUPPORT:
    return kWsaEProtoNoSupport;
  case ESOCKTNOSUPPORT:
    return kWsaESocktNoSupport;
  case EOPNOTSUPP:
    return kWsaEOpNotSupp;
  case EAFNOSUPPORT:
    return kWsaEAfNoSupport;
  case EADDRINUSE:
    return kWsaEAddrInUse;
  case EADDRNOTAVAIL:
    return kWsaEAddrNotAvail;
  case ENETDOWN:
    return kWsaENetDown;
  case ENETUNREACH:
    return kWsaENetUnreach;
  case ECONNABORTED:
    return kWsaEConnAborted;
  case ECONNRESET:
    return kWsaEConnReset;
  case ENOBUFS:
  case ENOMEM:
    return kWsaENoBufs;
  case EISCONN:
    return kWsaEIsConn;
  case ENOTCONN:
    return kWsaENotConn;
  case ESHUTDOWN:
  case EPIPE:
    return kWsaEShutdown;
  case ETIMEDOUT:
    return kWsaETimedOut;
  case ECONNREFUSED:
    return kWsaEConnRefused;
  case EHOSTUNREACH:
    return kWsaEHostUnreach;
  default:
    return kWsaEInval;
  }
}

std::uint32_t lookup_error(int result) {
  switch (result) {
  case EAI_NONAME:
    return kWsaHostNotFound;
  case EAI_AGAIN:
    return kWsaTryAgain;
  default:
    return kWsaNoRecovery;
  }
}

} // namespace win32guest::net
