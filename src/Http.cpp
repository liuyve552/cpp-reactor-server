#include "Http.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <utility>

namespace {

std::string trim(std::string value) {
    auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), notSpace));
    value.erase(std::find_if(value.rbegin(), value.rend(), notSpace).base(), value.end());
    return value;
}

std::string makeErrorBody(int code, const std::string& text) {
    std::ostringstream oss;
    oss << "<!doctype html><html><head><meta charset=\"utf-8\"><title>"
        << code << " " << text
        << "</title></head><body><h1>"
        << code << " " << text
        << "</h1></body></html>\n";
    return oss.str();
}

HttpResponse errorResponse(int code, const std::string& text) {
    HttpResponse response;
    response.statusCode = code;
    response.statusText = text;
    response.contentType = "text/html; charset=utf-8";
    response.body = makeErrorBody(code, text);
    response.keepAlive = false;
    return response;
}

} // namespace

std::string HttpResponse::toString() const {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << statusCode << ' ' << statusText << "\r\n";
    oss << "Server: CppReactorServer/1.0\r\n";
    oss << "Content-Type: " << contentType << "\r\n";
    oss << "Content-Length: " << body.size() << "\r\n";
    oss << "Connection: " << (keepAlive ? "keep-alive" : "close") << "\r\n";
    oss << "\r\n";
    oss << body;
    return oss.str();
}

bool HttpParser::parseRequest(const std::string& raw, HttpRequest& request, std::string& error) {
    std::istringstream stream(raw);
    std::string line;

    if (!std::getline(stream, line)) {
        error = "empty request";
        return false;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }

    std::istringstream firstLine(line);
    if (!(firstLine >> request.method >> request.path >> request.version)) {
        error = "bad request line";
        return false;
    }

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            break;
        }

        auto pos = line.find(':');
        if (pos == std::string::npos) {
            continue;
        }
        std::string key = trim(line.substr(0, pos));
        std::string value = trim(line.substr(pos + 1));
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        request.headers[key] = value;
    }

    return true;
}

StaticFileService::StaticFileService(std::string documentRoot)
    : documentRoot_(std::move(documentRoot)) {}

HttpResponse StaticFileService::handleRequest(const HttpRequest& request) const {
    if (request.method != "GET") {
        return errorResponse(405, "Method Not Allowed");
    }

    bool ok = false;
    std::string path = resolvePath(request.path, ok);
    if (!ok) {
        return errorResponse(403, "Forbidden");
    }

    std::filesystem::path fsPath(path);
    if (!std::filesystem::exists(fsPath) || !std::filesystem::is_regular_file(fsPath)) {
        return errorResponse(404, "Not Found");
    }

    std::ifstream file(fsPath, std::ios::binary);
    if (!file) {
        return errorResponse(500, "Internal Server Error");
    }

    std::ostringstream body;
    body << file.rdbuf();

    HttpResponse response;
    response.statusCode = 200;
    response.statusText = "OK";
    response.contentType = contentTypeFor(path);
    response.body = body.str();
    response.keepAlive = false;
    return response;
}

std::string StaticFileService::resolvePath(const std::string& requestPath, bool& ok) const {
    ok = false;
    std::string decoded = urlDecode(requestPath);
    auto query = decoded.find('?');
    if (query != std::string::npos) {
        decoded = decoded.substr(0, query);
    }
    if (decoded.empty() || decoded[0] != '/') {
        return {};
    }
    if (decoded == "/") {
        decoded = "/index.html";
    }

    std::filesystem::path root = std::filesystem::weakly_canonical(documentRoot_);
    std::filesystem::path relative = std::filesystem::path(decoded).relative_path().lexically_normal();
    std::filesystem::path candidate = (root / relative).lexically_normal();

    std::filesystem::path relativeToRoot = candidate.lexically_relative(root);
    std::string relativeText = relativeToRoot.generic_string();
    if (relativeText.empty() || relativeText == ".." || relativeText.rfind("../", 0) == 0) {
        return {};
    }

    const std::string candidateText = candidate.string();

    ok = true;
    return candidateText;
}

std::string StaticFileService::urlDecode(const std::string& value) {
    std::string result;
    result.reserve(value.size());

    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '%' && i + 2 < value.size()) {
            char hex[3] = {value[i + 1], value[i + 2], '\0'};
            char* end = nullptr;
            long decoded = std::strtol(hex, &end, 16);
            if (end != hex + 2) {
                result.push_back(value[i]);
            } else {
                result.push_back(static_cast<char>(decoded));
                i += 2;
            }
        } else if (value[i] == '+') {
            result.push_back(' ');
        } else {
            result.push_back(value[i]);
        }
    }

    return result;
}

std::string StaticFileService::contentTypeFor(const std::string& path) {
    std::filesystem::path fsPath(path);
    std::string ext = fsPath.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
    if (ext == ".txt") return "text/plain; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".js") return "application/javascript; charset=utf-8";
    if (ext == ".json") return "application/json; charset=utf-8";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".png") return "image/png";
    if (ext == ".gif") return "image/gif";
    if (ext == ".svg") return "image/svg+xml";
    return "application/octet-stream";
}

