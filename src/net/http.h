// Small HTTP/1.1 client over a plain or TLS socket: redirects, chunked bodies,
// keep-alive, and the ICY dialect that internet radio servers speak.
#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>

// Implemented in socket_esp.cpp for the device and in sim/ for the PC.
class Socket {
public:
    virtual ~Socket() {}
    virtual bool connect(const std::string& host, int port, bool tls) = 0;
    virtual int read(char* buf, int n, int timeoutMs) = 0;     // 0 = timeout, -1 = closed
    virtual bool write(const char* data, size_t n) = 0;
    virtual bool connected() = 0;
    virtual void close() = 0;
    static std::unique_ptr<Socket> create();
};

class Http {
public:
    using Headers = std::vector<std::pair<std::string, std::string>>;
    bool get(const std::string& url, const Headers& h = {}) { return request("GET", url, h, ""); }
    bool request(const char* method, const std::string& url, const Headers& h, const std::string& body);
    int status() const { return _status; }
    std::string header(const char* name) const;                // response header, "" if absent
    int read(char* buf, int n);                                // 0 = end, -1 = error
    bool readAll(std::string& out, size_t max);
    void drain();                                              // lets the connection be reused
    void close();
    const std::string& error() const { return _error; }
    std::string finalUrl() const { return _url; }
    int timeoutMs = 12000;

private:
    bool once(const char* method, const std::string& url, const Headers& h, const std::string& body);
    int raw(char* buf, int n);
    bool lineIn(std::string& out);
    bool fail(const std::string& e) { _error = e; close(); return false; }
    std::unique_ptr<Socket> _sock;
    std::string _peer, _url, _error;
    Headers _res;
    int _status = 0;
    long long _left = -1;              // body bytes left, -1 = until close
    bool _chunked = false, _done = false, _keep = false;
    char _buf[512];
    int _pos = 0, _len = 0;
};
