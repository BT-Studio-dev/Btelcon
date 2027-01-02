// HTTP/1.1 over a TlsStream: the part that does not care whose TLS it is (OpenSSL: tls_http.cpp; Mbed TLS on Windows XP: tls_mbed.cpp).
#include "falcon/platform/tls_http.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>

namespace falcon {

namespace {

std::string lowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

int TlsStream::read(char* buffer, std::size_t size) {
    if (size == 0) return 0;
    if (bufferedAt_ < buffered_.size()) {
        const std::size_t n = std::min(size, buffered_.size() - bufferedAt_);
        buffered_.copy(buffer, n, bufferedAt_);
        bufferedAt_ += n;
        if (bufferedAt_ == buffered_.size()) {
            buffered_.clear();
            bufferedAt_ = 0;
        }
        return static_cast<int>(n);
    }
    return receive(buffer, size);
}

bool TlsStream::readLine(std::string& line) {
    line.clear();
    for (;;) {
        for (; bufferedAt_ < buffered_.size(); ++bufferedAt_) {
            const char c = buffered_[bufferedAt_];
            if (c == '\n') {
                ++bufferedAt_;
                if (!line.empty() && line.back() == '\r') line.pop_back();
                return true;
            }
            line.push_back(c);
            if (line.size() > 65536) return false;  // (not a header line any more)
        }
        buffered_.clear();
        bufferedAt_ = 0;
        char chunk[4096];
        const int got = receive(chunk, sizeof chunk);
        if (got <= 0) return false;
        buffered_.assign(chunk, static_cast<std::size_t>(got));
    }
}

std::string HttpHead::header(const std::string& name) const {
    const std::string wanted = lowerAscii(name);
    for (const auto& [key, value] : headers) {
        if (lowerAscii(key) == wanted) return value;
    }
    return {};
}

bool sendHttpRequest(TlsStream& stream, const std::string& method, const std::string& host, const std::string& path, const HttpHeaderList& headers, const std::string& body, bool keepAlive,
                     std::string& error) {
    std::string request = method + " " + path + " HTTP/1.1\r\nHost: " + host + "\r\n";
    for (const auto& [key, value] : headers) request += key + ": " + value + "\r\n";
    if (!body.empty() || method == "POST" || method == "PUT") request += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    if (!keepAlive) request += "Connection: close\r\n";
    request += "\r\n";
    if (!stream.writeAll(request.data(), request.size()) || (!body.empty() && !stream.writeAll(body.data(), body.size()))) {
        error = "the request could not be sent";
        return false;
    }
    return true;
}

bool readHttpHead(TlsStream& stream, HttpHead& head, std::string& error) {
    for (;;) {  // (an interim 1xx answer is followed by the real one)
        head = HttpHead{};
        std::string line;
        if (!stream.readLine(line)) {
            error = "the server closed the connection without an answer";
            return false;
        }
        if (line.compare(0, 5, "HTTP/") != 0) {
            error = "an answer that is not HTTP";
            return false;
        }
        const std::size_t space = line.find(' ');
        head.version = line.substr(0, space);
        head.status = space == std::string::npos ? 0 : std::atoi(line.c_str() + space + 1);
        while (stream.readLine(line) && !line.empty()) {
            const std::size_t colon = line.find(':');
            if (colon == std::string::npos) continue;
            std::size_t from = colon + 1;
            while (from < line.size() && (line[from] == ' ' || line[from] == '\t')) ++from;
            head.headers.emplace_back(line.substr(0, colon), line.substr(from));
        }
        if (head.status >= 200 || head.status == 101) return true;
        if (head.status < 100) {
            error = "an answer that is not HTTP";
            return false;
        }
    }
}

bool readHttpBody(TlsStream& stream, const HttpHead& head, const std::function<bool(const char*, std::size_t)>& sink, bool& reusable, std::string& error) {
    reusable = false;
    const std::string connection = lowerAscii(head.header("Connection"));
    const bool keepAlive = head.version != "HTTP/1.0" && connection.find("close") == std::string::npos;
    char buffer[16384];
    const auto stopped = [&] {
        error = "cancelled";
        return false;
    };
    const auto readExactly = [&](std::uint64_t count) {  // false: cut short (error set) or stopped by the sink (error "cancelled")
        while (count > 0) {
            const int got = stream.read(buffer, static_cast<std::size_t>(std::min<std::uint64_t>(count, sizeof buffer)));
            if (got <= 0) {
                error = "the connection broke while reading";
                return false;
            }
            count -= static_cast<std::uint64_t>(got);
            if (!sink(buffer, static_cast<std::size_t>(got))) return stopped();
        }
        return true;
    };

    if (head.status == 204 || head.status == 304 || (head.status >= 100 && head.status < 200)) {
        reusable = keepAlive;
        return true;
    }
    if (lowerAscii(head.header("Transfer-Encoding")).find("chunked") != std::string::npos) {
        std::string line;
        for (;;) {
            if (!stream.readLine(line)) {
                error = "the connection broke while reading";
                return false;
            }
            const std::uint64_t size = std::strtoull(line.c_str(), nullptr, 16);  // (a chunk extension after ';' is ignored)
            if (size == 0) break;
            if (!readExactly(size)) return false;
            if (!stream.readLine(line)) {  // the line end after the chunk
                error = "the connection broke while reading";
                return false;
            }
        }
        while (stream.readLine(line) && !line.empty()) {  // (trailers)
        }
        reusable = keepAlive;
        return true;
    }
    if (const std::string length = head.header("Content-Length"); !length.empty()) {
        if (!readExactly(std::strtoull(length.c_str(), nullptr, 10))) return false;
        reusable = keepAlive;
        return true;
    }
    for (;;) {  // until the server closes the connection
        const int got = stream.read(buffer, sizeof buffer);
        if (got == 0) return true;
        if (got < 0) {
            error = "the connection broke while reading";
            return false;
        }
        if (!sink(buffer, static_cast<std::size_t>(got))) return stopped();
    }
}

bool parseHttpsUrl(const std::string& url, HttpsUrl& out) {
    constexpr const char* kScheme = "https://";
    if (url.compare(0, 8, kScheme) != 0) return false;
    const std::size_t hostStart = 8;
    const std::size_t pathStart = url.find_first_of("/?#", hostStart);
    std::string authority = url.substr(hostStart, pathStart == std::string::npos ? std::string::npos : pathStart - hostStart);
    if (authority.empty() || authority.find('@') != std::string::npos) return false;  // (no user names in addresses)
    out.port = 443;
    if (const std::size_t colon = authority.rfind(':'); colon != std::string::npos && authority.find(']') == std::string::npos) {
        out.port = std::atoi(authority.c_str() + colon + 1);
        authority.resize(colon);
        if (out.port <= 0 || out.port > 65535) return false;
    }
    out.host = authority;
    std::string rest = pathStart == std::string::npos ? "/" : url.substr(pathStart);
    if (const std::size_t fragment = rest.find('#'); fragment != std::string::npos) rest.resize(fragment);
    if (rest.empty() || rest[0] != '/') rest.insert(rest.begin(), '/');
    out.path = rest;
    return !out.host.empty();
}

}  // namespace falcon
