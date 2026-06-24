#pragma once

#include <string>
#include <unordered_map>

struct HttpRequest {
    std::string method;
    std::string path;
    std::string version;
    std::unordered_map<std::string, std::string> headers;
};

struct HttpResponse {
    int statusCode = 200;
    std::string statusText = "OK";
    std::string contentType = "text/plain";
    std::string body;
    bool keepAlive = false;

    std::string toString() const;
};

class HttpParser {
public:
    static bool parseRequest(const std::string& raw, HttpRequest& request, std::string& error);
};

class StaticFileService {
public:
    explicit StaticFileService(std::string documentRoot);
    HttpResponse handleRequest(const HttpRequest& request) const;

private:
    std::string resolvePath(const std::string& requestPath, bool& ok) const;
    static std::string urlDecode(const std::string& value);
    static std::string contentTypeFor(const std::string& path);

    std::string documentRoot_;
};

