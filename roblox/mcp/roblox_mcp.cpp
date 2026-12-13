#include "roblox_mcp.hpp"

#include <cctype>
#include <cstdint>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace mythical::roblox {
namespace {

constexpr std::size_t kMaxLineSize = 1024 * 1024;
constexpr std::size_t kMaxResponseSize = 2 * 1024 * 1024;
constexpr char kBridgeHost[] = "127.0.0.1";
constexpr unsigned short kBridgePort = 17841;

struct JsonNumber {
    std::string value;
};

struct JsonValue {
    using Array = std::vector<JsonValue>;
    using Object = std::map<std::string, JsonValue>;
    using Storage = std::variant<std::nullptr_t, bool, JsonNumber, std::string, Array, Object>;

    Storage value = nullptr;

    JsonValue() = default;
    JsonValue(std::nullptr_t) : value(nullptr) {}
    JsonValue(bool item) : value(item) {}
    JsonValue(const char* item) : value(std::string(item)) {}
    JsonValue(std::string item) : value(std::move(item)) {}
    JsonValue(JsonNumber item) : value(std::move(item)) {}
    JsonValue(Array item) : value(std::move(item)) {}
    JsonValue(Object item) : value(std::move(item)) {}

    const Object* object() const { return std::get_if<Object>(&value); }
    const Array* array() const { return std::get_if<Array>(&value); }
    const std::string* string() const { return std::get_if<std::string>(&value); }
    const JsonValue* get(const std::string& key) const
    {
        const auto* fields = object();
        if (!fields) return nullptr;
        const auto found = fields->find(key);
        return found == fields->end() ? nullptr : &found->second;
    }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& source) : source_(source) {}

    bool parse(JsonValue& value)
    {
        skipWhitespace();
        if (!parseValue(value, 0)) return false;
        skipWhitespace();
        return position_ == source_.size();
    }

private:
    const std::string& source_;
    std::size_t position_ = 0;

    void skipWhitespace()
    {
        while (position_ < source_.size() &&
               std::isspace(static_cast<unsigned char>(source_[position_]))) {
            ++position_;
        }
    }

    bool parseValue(JsonValue& value, unsigned depth)
    {
        if (depth > 64 || position_ >= source_.size()) return false;
        skipWhitespace();
        if (position_ >= source_.size()) return false;

        const char current = source_[position_];
        if (current == '{') return parseObject(value, depth + 1);
        if (current == '[') return parseArray(value, depth + 1);
        if (current == '"') {
            std::string text;
            if (!parseString(text)) return false;
            value = std::move(text);
            return true;
        }
        if (current == 't' && consumeLiteral("true")) {
            value = true;
            return true;
        }
        if (current == 'f' && consumeLiteral("false")) {
            value = false;
            return true;
        }
        if (current == 'n' && consumeLiteral("null")) {
            value = nullptr;
            return true;
        }
        return parseNumber(value);
    }

    bool consumeLiteral(const char* literal)
    {
        const std::string expected(literal);
        if (source_.compare(position_, expected.size(), expected) != 0) return false;
        position_ += expected.size();
        return true;
    }

    static void appendUtf8(std::string& output, std::uint32_t codepoint)
    {
        if (codepoint <= 0x7f) {
            output.push_back(static_cast<char>(codepoint));
        } else if (codepoint <= 0x7ff) {
            output.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
            output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        } else if (codepoint <= 0xffff) {
            output.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
            output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
            output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        } else {
            output.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
            output.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
            output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
            output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        }
    }

    bool parseHexQuad(std::uint32_t& result)
    {
        if (position_ + 4 > source_.size()) return false;
        result = 0;
        for (int i = 0; i < 4; ++i) {
            const char ch = source_[position_++];
            result <<= 4;
            if (ch >= '0' && ch <= '9') result |= static_cast<std::uint32_t>(ch - '0');
            else if (ch >= 'a' && ch <= 'f') result |= static_cast<std::uint32_t>(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') result |= static_cast<std::uint32_t>(ch - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool parseString(std::string& result)
    {
        if (position_ >= source_.size() || source_[position_++] != '"') return false;
        while (position_ < source_.size()) {
            const unsigned char ch = static_cast<unsigned char>(source_[position_++]);
            if (ch == '"') return true;
            if (ch < 0x20) return false;
            if (ch != '\\') {
                result.push_back(static_cast<char>(ch));
                continue;
            }
            if (position_ >= source_.size()) return false;
            const char escaped = source_[position_++];
            switch (escaped) {
                case '"': result.push_back('"'); break;
                case '\\': result.push_back('\\'); break;
                case '/': result.push_back('/'); break;
                case 'b': result.push_back('\b'); break;
                case 'f': result.push_back('\f'); break;
                case 'n': result.push_back('\n'); break;
                case 'r': result.push_back('\r'); break;
                case 't': result.push_back('\t'); break;
                case 'u': {
                    std::uint32_t codepoint = 0;
                    if (!parseHexQuad(codepoint)) return false;
                    if (codepoint >= 0xd800 && codepoint <= 0xdbff) {
                        if (position_ + 2 > source_.size() ||
                            source_[position_] != '\\' ||
                            source_[position_ + 1] != 'u') return false;
                        position_ += 2;
                        std::uint32_t low = 0;
                        if (!parseHexQuad(low) || low < 0xdc00 || low > 0xdfff) return false;
                        codepoint = 0x10000 + ((codepoint - 0xd800) << 10) + (low - 0xdc00);
                    } else if (codepoint >= 0xdc00 && codepoint <= 0xdfff) {
                        return false;
                    }
                    appendUtf8(result, codepoint);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }

    bool parseObject(JsonValue& result, unsigned depth)
    {
        ++position_;
        JsonValue::Object fields;
        skipWhitespace();
        if (position_ < source_.size() && source_[position_] == '}') {
            ++position_;
            result = std::move(fields);
            return true;
        }
        while (position_ < source_.size()) {
            skipWhitespace();
            std::string key;
            if (!parseString(key)) return false;
            skipWhitespace();
            if (position_ >= source_.size() || source_[position_++] != ':') return false;
            JsonValue item;
            if (!parseValue(item, depth)) return false;
            if (!fields.emplace(std::move(key), std::move(item)).second) return false;
            skipWhitespace();
            if (position_ >= source_.size()) return false;
            const char separator = source_[position_++];
            if (separator == '}') {
                result = std::move(fields);
                return true;
            }
            if (separator != ',') return false;
        }
        return false;
    }

    bool parseArray(JsonValue& result, unsigned depth)
    {
        ++position_;
        JsonValue::Array items;
        skipWhitespace();
        if (position_ < source_.size() && source_[position_] == ']') {
            ++position_;
            result = std::move(items);
            return true;
        }
        while (position_ < source_.size()) {
            JsonValue item;
            if (!parseValue(item, depth)) return false;
            items.push_back(std::move(item));
            skipWhitespace();
            if (position_ >= source_.size()) return false;
            const char separator = source_[position_++];
            if (separator == ']') {
                result = std::move(items);
                return true;
            }
            if (separator != ',') return false;
        }
        return false;
    }

    bool parseNumber(JsonValue& result)
    {
        const std::size_t start = position_;
        if (source_[position_] == '-') ++position_;
        if (position_ >= source_.size()) return false;
        if (source_[position_] == '0') {
            ++position_;
        } else {
            if (source_[position_] < '1' || source_[position_] > '9') return false;
            while (position_ < source_.size() &&
                   std::isdigit(static_cast<unsigned char>(source_[position_]))) ++position_;
        }
        if (position_ < source_.size() && source_[position_] == '.') {
            ++position_;
            const std::size_t fractionStart = position_;
            while (position_ < source_.size() &&
                   std::isdigit(static_cast<unsigned char>(source_[position_]))) ++position_;
            if (fractionStart == position_) return false;
        }
        if (position_ < source_.size() && (source_[position_] == 'e' || source_[position_] == 'E')) {
            ++position_;
            if (position_ < source_.size() && (source_[position_] == '+' || source_[position_] == '-')) {
                ++position_;
            }
            const std::size_t exponentStart = position_;
            while (position_ < source_.size() &&
                   std::isdigit(static_cast<unsigned char>(source_[position_]))) ++position_;
            if (exponentStart == position_) return false;
        }
        result = JsonNumber{source_.substr(start, position_ - start)};
        return true;
    }
};

std::string escapeJson(const std::string& text)
{
    std::ostringstream result;
    for (unsigned char ch : text) {
        switch (ch) {
            case '"': result << "\\\""; break;
            case '\\': result << "\\\\"; break;
            case '\b': result << "\\b"; break;
            case '\f': result << "\\f"; break;
            case '\n': result << "\\n"; break;
            case '\r': result << "\\r"; break;
            case '\t': result << "\\t"; break;
            default:
                if (ch < 0x20) {
                    const char* digits = "0123456789abcdef";
                    result << "\\u00" << digits[ch >> 4] << digits[ch & 0x0f];
                } else {
                    result << static_cast<char>(ch);
                }
        }
    }
    return result.str();
}

std::string serialize(const JsonValue& value)
{
    if (std::holds_alternative<std::nullptr_t>(value.value)) return "null";
    if (const auto* boolean = std::get_if<bool>(&value.value)) return *boolean ? "true" : "false";
    if (const auto* number = std::get_if<JsonNumber>(&value.value)) return number->value;
    if (const auto* text = value.string()) return "\"" + escapeJson(*text) + "\"";
    if (const auto* array = value.array()) {
        std::string output = "[";
        for (std::size_t i = 0; i < array->size(); ++i) {
            if (i) output += ',';
            output += serialize((*array)[i]);
        }
        return output + "]";
    }
    const auto* object = value.object();
    std::string output = "{";
    bool first = true;
    for (const auto& field : *object) {
        if (!first) output += ',';
        first = false;
        output += "\"" + escapeJson(field.first) + "\":" + serialize(field.second);
    }
    return output + "}";
}

JsonValue makeObject(std::initializer_list<std::pair<const std::string, JsonValue>> fields)
{
    return JsonValue(JsonValue::Object(fields));
}

std::string getString(const JsonValue* value, const std::string& fallback = {})
{
    const auto* text = value ? value->string() : nullptr;
    return text ? *text : fallback;
}

struct HttpResult {
    bool success = false;
    int statusCode = 0;
    std::string body;
    std::string error;
};

#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket kInvalidSocket = INVALID_SOCKET;
void closeSocket(Socket socket) { closesocket(socket); }
#else
using Socket = int;
constexpr Socket kInvalidSocket = -1;
void closeSocket(Socket socket) { close(socket); }
#endif

class SocketRuntime {
public:
    SocketRuntime()
    {
#ifdef _WIN32
        WSADATA data{};
        active_ = WSAStartup(MAKEWORD(2, 2), &data) == 0;
#else
        active_ = true;
#endif
    }

    ~SocketRuntime()
    {
#ifdef _WIN32
        if (active_) WSACleanup();
#endif
    }

    bool active() const { return active_; }

private:
    bool active_ = false;
};

bool sendAll(Socket socket, const std::string& data)
{
    std::size_t sent = 0;
    while (sent < data.size()) {
#ifdef _WIN32
        const int count = send(socket, data.data() + sent,
                               static_cast<int>(data.size() - sent), 0);
#else
        const ssize_t count = send(socket, data.data() + sent, data.size() - sent, 0);
#endif
        if (count <= 0) return false;
        sent += static_cast<std::size_t>(count);
    }
    return true;
}

HttpResult bridgeRequest(const std::string& path, const std::string& body = {})
{
    HttpResult result;
    SocketRuntime runtime;
    if (!runtime.active()) {
        result.error = "Could not initialise the local network client.";
        return result;
    }

    Socket socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (socket == kInvalidSocket) {
        result.error = "Could not create a connection to Mythical.";
        return result;
    }

#ifdef _WIN32
    const DWORD timeout = 60000;
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO,
               reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO,
               reinterpret_cast<const char*>(&timeout), sizeof(timeout));
#else
    const timeval timeout{60, 0};
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
#endif

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(kBridgePort);
    if (inet_pton(AF_INET, kBridgeHost, &address.sin_addr) != 1 ||
        connect(socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        closeSocket(socket);
        result.error = "Mythical is not running. Start the Mythical AI app and retry.";
        return result;
    }

    const std::string method = body.empty() ? "GET" : "POST";
    std::ostringstream request;
    request << method << ' ' << path << " HTTP/1.1\r\n"
            << "Host: " << kBridgeHost << ':' << kBridgePort << "\r\n"
            << "Connection: close\r\n";
    if (!body.empty()) {
        request << "Content-Type: application/json\r\n"
                << "Content-Length: " << body.size() << "\r\n";
    }
    request << "\r\n" << body;

    if (!sendAll(socket, request.str())) {
        closeSocket(socket);
        result.error = "Could not send the request to Mythical.";
        return result;
    }

    std::string response;
    char buffer[8192];
    for (;;) {
#ifdef _WIN32
        const int count = recv(socket, buffer, sizeof(buffer), 0);
#else
        const ssize_t count = recv(socket, buffer, sizeof(buffer), 0);
#endif
        if (count == 0) break;
        if (count < 0) {
            closeSocket(socket);
            result.error = "Timed out or failed while receiving Mythical's response.";
            return result;
        }
        if (response.size() + static_cast<std::size_t>(count) > kMaxResponseSize) {
            closeSocket(socket);
            result.error = "Mythical's response exceeded the size limit.";
            return result;
        }
        response.append(buffer, static_cast<std::size_t>(count));
    }
    closeSocket(socket);

    const std::size_t headerEnd = response.find("\r\n\r\n");
    if (headerEnd == std::string::npos) {
        result.error = "Mythical returned an invalid HTTP response.";
        return result;
    }
    const std::size_t firstSpace = response.find(' ');
    if (firstSpace == std::string::npos || firstSpace >= headerEnd) {
        result.error = "Mythical returned an invalid HTTP status.";
        return result;
    }
    try {
        result.statusCode = std::stoi(response.substr(firstSpace + 1, 3));
    } catch (const std::exception&) {
        result.error = "Mythical returned an invalid HTTP status.";
        return result;
    }
    result.body = response.substr(headerEnd + 4);
    result.success = result.statusCode >= 200 && result.statusCode < 300;
    if (!result.success) {
        JsonValue errorJson;
        if (JsonParser(result.body).parse(errorJson)) {
            result.error = getString(errorJson.get("error"));
        }
        if (result.error.empty()) result.error = "Mythical returned HTTP " + std::to_string(result.statusCode) + ".";
    }
    return result;
}

JsonValue rpcError(const JsonValue& id, int code, const std::string& message)
{
    return makeObject({
        {"jsonrpc", "2.0"},
        {"id", id},
        {"error", makeObject({{"code", JsonNumber{std::to_string(code)}}, {"message", message}})}
    });
}

JsonValue rpcResult(const JsonValue& id, JsonValue result)
{
    return makeObject({
        {"jsonrpc", "2.0"},
        {"id", id},
        {"result", std::move(result)}
    });
}

JsonValue textToolResult(const std::string& text, bool isError)
{
    JsonValue::Array content;
    content.emplace_back(makeObject({{"type", "text"}, {"text", text}}));
    return makeObject({
        {"content", std::move(content)},
        {"isError", isError}
    });
}

JsonValue toolsList()
{
    JsonValue::Array tools;
    tools.emplace_back(makeObject({
        {"name", "ask_mythical"},
        {"description", "Ask Mythical AI for a Roblox Studio, Luau, or general development answer. Requires the Mythical AI local bridge to be running."},
        {"inputSchema", makeObject({
            {"type", "object"},
            {"properties", makeObject({
                {"message", makeObject({{"type", "string"}, {"description", "Question or task to answer."}})},
                {"model", makeObject({
                    {"type", "string"},
                    {"enum", JsonValue::Array{"roblox", "xire", "freyku"}},
                    {"default", "roblox"},
                    {"description", "roblox gives Roblox/Luau-focused answers; xire and freyku select the corresponding Mythical model."}
                })}
            })},
            {"required", JsonValue::Array{"message"}}
        })}
    }));
    tools.emplace_back(makeObject({
        {"name", "mythical_status"},
        {"description", "Check whether the Mythical AI bridge and model backends are available."},
        {"inputSchema", makeObject({
            {"type", "object"},
            {"properties", makeObject({})}
        })}
    }));
    return makeObject({{"tools", std::move(tools)}});
}

JsonValue processToolCall(const JsonValue& params)
{
    const std::string name = getString(params.get("name"));
    const JsonValue* arguments = params.get("arguments");
    if (name == "mythical_status") {
        if (arguments && !arguments->object()) {
            return textToolResult("Tool arguments must be a JSON object.", true);
        }
        const HttpResult response = bridgeRequest("/status");
        if (!response.success) return textToolResult(response.error, true);
        return textToolResult(response.body, false);
    }

    if (name != "ask_mythical") {
        return textToolResult("Unknown tool: " + name, true);
    }
    if (!arguments || !arguments->object()) {
        return textToolResult("Tool arguments must be a JSON object.", true);
    }

    const std::string message = getString(arguments->get("message"));
    if (message.empty()) return textToolResult("The message argument is required.", true);
    const JsonValue* modelValue = arguments->get("model");
    if (modelValue && !modelValue->string()) {
        return textToolResult("model must be a string.", true);
    }
    const std::string model = getString(modelValue, "roblox");
    if (model != "roblox" && model != "xire" && model != "freyku") {
        return textToolResult("model must be one of: roblox, xire, freyku.", true);
    }

    const std::string requestBody = serialize(makeObject({
        {"model", model},
        {"message", message}
    }));
    const HttpResult response = bridgeRequest("/message", requestBody);
    if (!response.success) return textToolResult(response.error, true);

    JsonValue answer;
    if (!JsonParser(response.body).parse(answer)) {
        return textToolResult("Mythical returned malformed JSON.", true);
    }
    const std::string content = getString(answer.get("content"));
    if (content.empty()) return textToolResult("Mythical returned an empty answer.", true);
    return textToolResult(content, false);
}

JsonValue handleRequest(const JsonValue& request)
{
    const JsonValue* id = request.get("id");
    const JsonValue nullId(nullptr);
    const JsonValue& responseId = id ? *id : nullId;
    const std::string method = getString(request.get("method"));
    const JsonValue* params = request.get("params");

    if (method == "initialize") {
        const std::string version = getString(params ? params->get("protocolVersion") : nullptr, "2024-11-05");
        return rpcResult(responseId, makeObject({
            {"protocolVersion", version},
            {"capabilities", makeObject({{"tools", makeObject({})}})},
            {"serverInfo", makeObject({{"name", "mythical-roblox-mcp"}, {"version", "1.0.0"}})}
        }));
    }
    if (method == "ping") return rpcResult(responseId, makeObject({}));
    if (method == "tools/list") return rpcResult(responseId, toolsList());
    if (method == "tools/call") {
        if (!params || !params->object()) {
            return rpcError(responseId, -32602, "tools/call requires an object in params.");
        }
        return rpcResult(responseId, processToolCall(*params));
    }
    return rpcError(responseId, -32601, "Method not found.");
}

} // namespace

int runMcpServer(std::istream& input, std::ostream& output)
{
    for (;;) {
        std::string line;
        bool oversized = false;
        int character = std::char_traits<char>::eof();
        while ((character = input.get()) != std::char_traits<char>::eof() && character != '\n') {
            if (line.size() == kMaxLineSize) {
                oversized = true;
                line.clear();
                continue;
            }
            if (!oversized) line.push_back(static_cast<char>(character));
        }

        if (character == std::char_traits<char>::eof() && line.empty() && !oversized) {
            break;
        }
        if (oversized) {
            output << serialize(rpcError(JsonValue(nullptr), -32700, "Request exceeds the size limit.")) << '\n';
            output.flush();
        } else {
            JsonValue request;
            if (!JsonParser(line).parse(request) || !request.object()) {
                output << serialize(rpcError(JsonValue(nullptr), -32700, "Parse error.")) << '\n';
                output.flush();
            } else if (request.get("id")) {
                output << serialize(handleRequest(request)) << '\n';
                output.flush();
            }
        }

        if (character == std::char_traits<char>::eof()) break;
    }
    return input.bad() ? 1 : 0;
}

} // namespace mythical::roblox

int main()
{
    return mythical::roblox::runMcpServer(std::cin, std::cout);
}