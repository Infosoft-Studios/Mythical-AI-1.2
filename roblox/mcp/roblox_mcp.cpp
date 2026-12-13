#include "roblox_mcp.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iostream>
#include <initializer_list>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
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
constexpr std::size_t kMaxResponseSize = 32 * 1024 * 1024;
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
    const bool* boolean() const { return std::get_if<bool>(&value); }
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

class RobloxStudioMcp {
public:
    ~RobloxStudioMcp() { stop(); }

    bool available()
    {
        std::string error;
        return start(error);
    }

    const std::vector<JsonValue>& tools()
    {
        std::string error;
        if (!start(error)) {
            lastError_ = std::move(error);
            return tools_;
        }
        return tools_;
    }

    bool hasTool(const std::string& name)
    {
        tools();
        return toolNames_.find(name) != toolNames_.end();
    }

    const std::string& lastError() const { return lastError_; }

    bool callTool(const std::string& name, const JsonValue& arguments, JsonValue& result)
    {
        std::string error;
        if (!start(error)) {
            lastError_ = std::move(error);
            return false;
        }
        if (toolNames_.find(name) == toolNames_.end()) {
            lastError_ = "Roblox Studio does not provide the requested tool: " + name;
            return false;
        }

        JsonValue response;
        const JsonValue request = makeObject({
            {"jsonrpc", "2.0"},
            {"id", JsonNumber{"3"}},
            {"method", "tools/call"},
            {"params", makeObject({
                {"name", name},
                {"arguments", arguments}
            })}
        });
        if (!exchange(request, response, error)) {
            lastError_ = std::move(error);
            return false;
        }
        if (const JsonValue* rpcErrorValue = response.get("error")) {
            lastError_ = getString(rpcErrorValue->get("message"), "Roblox Studio MCP returned an error.");
            return false;
        }
        const JsonValue* responseResult = response.get("result");
        if (!responseResult) {
            lastError_ = "Roblox Studio MCP returned no tool result.";
            return false;
        }
        result = *responseResult;
        lastError_.clear();
        return true;
    }

private:
    std::vector<JsonValue> tools_;
    std::set<std::string> toolNames_;
    std::string lastError_;
    bool initialized_ = false;

#ifdef _WIN32
    HANDLE process_ = nullptr;
    HANDLE input_ = nullptr;
    HANDLE output_ = nullptr;
    std::string pendingOutput_;

    bool start(std::string& error)
    {
        if (initialized_) return true;
        lastError_.clear();
        if (process_) stop();

        char localAppData[MAX_PATH]{};
        const DWORD length = GetEnvironmentVariableA(
            "LOCALAPPDATA",
            localAppData,
            static_cast<DWORD>(sizeof(localAppData))
        );
        if (length == 0 || length >= sizeof(localAppData)) {
            error = "LOCALAPPDATA is unavailable; cannot locate Roblox Studio's MCP server.";
            return false;
        }

        const std::string launcher =
            std::string(localAppData, length) + "\\Roblox\\mcp.bat";
        const DWORD attributes = GetFileAttributesA(launcher.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES ||
            (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            error = "Roblox Studio MCP launcher was not found at " + launcher;
            return false;
        }

        SECURITY_ATTRIBUTES security{};
        security.nLength = sizeof(security);
        security.bInheritHandle = TRUE;
        HANDLE childInput = nullptr;
        HANDLE childOutput = nullptr;
        if (!CreatePipe(&childInput, &input_, &security, 0) ||
            !CreatePipe(&output_, &childOutput, &security, 0)) {
            if (childInput) CloseHandle(childInput);
            if (input_) CloseHandle(input_);
            if (output_) CloseHandle(output_);
            input_ = output_ = nullptr;
            error = "Could not create pipes for Roblox Studio MCP.";
            return false;
        }
        SetHandleInformation(input_, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(output_, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOA startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = childInput;
        startup.hStdOutput = childOutput;
        startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
        PROCESS_INFORMATION processInfo{};

        std::string commandLine =
            "cmd.exe /d /s /c \"\"" + launcher + "\"\"";
        std::vector<char> mutableCommand(commandLine.begin(), commandLine.end());
        mutableCommand.push_back('\0');
        const BOOL created = CreateProcessA(
            nullptr,
            mutableCommand.data(),
            nullptr,
            nullptr,
            TRUE,
            CREATE_NO_WINDOW,
            nullptr,
            nullptr,
            &startup,
            &processInfo
        );
        CloseHandle(childInput);
        CloseHandle(childOutput);
        if (!created) {
            CloseHandle(input_);
            CloseHandle(output_);
            input_ = output_ = nullptr;
            error = "Could not start Roblox Studio's MCP launcher.";
            return false;
        }

        CloseHandle(processInfo.hThread);
        process_ = processInfo.hProcess;

        JsonValue initializeResponse;
        const JsonValue initializeRequest = makeObject({
            {"jsonrpc", "2.0"},
            {"id", JsonNumber{"1"}},
            {"method", "initialize"},
            {"params", makeObject({
                {"protocolVersion", "2024-11-05"},
                {"capabilities", makeObject({})},
                {"clientInfo", makeObject({{"name", "Mythical Roblox MCP"}, {"version", "1.0.0"}})}
            })}
        });
        if (!exchange(initializeRequest, initializeResponse, error) ||
            initializeResponse.get("error") != nullptr) {
            if (error.empty()) error = "Roblox Studio MCP failed to initialize.";
            stop();
            return false;
        }

        if (!writeLine(R"({"jsonrpc":"2.0","method":"notifications/initialized"})")) {
            error = "Could not initialize the Roblox Studio MCP session.";
            stop();
            return false;
        }

        JsonValue listResponse;
        const JsonValue listRequest = makeObject({
            {"jsonrpc", "2.0"},
            {"id", JsonNumber{"2"}},
            {"method", "tools/list"}
        });
        if (!exchange(listRequest, listResponse, error) ||
            listResponse.get("error") != nullptr) {
            if (error.empty()) error = "Could not list Roblox Studio MCP tools.";
            stop();
            return false;
        }
        const JsonValue* listResult = listResponse.get("result");
        const JsonValue* listedTools = listResult ? listResult->get("tools") : nullptr;
        const auto* toolArray = listedTools ? listedTools->array() : nullptr;
        if (!toolArray) {
            error = "Roblox Studio MCP returned an invalid tool list.";
            stop();
            return false;
        }

        tools_ = *toolArray;
        toolNames_.clear();
        for (const JsonValue& tool : tools_) {
            const std::string name = getString(tool.get("name"));
            if (!name.empty()) toolNames_.insert(name);
        }
        initialized_ = true;
        lastError_.clear();
        return true;
    }

    bool writeLine(const std::string& line)
    {
        if (!input_) return false;
        const std::string data = line + '\n';
        std::size_t written = 0;
        while (written < data.size()) {
            DWORD count = 0;
            const DWORD remaining = static_cast<DWORD>(
                std::min<std::size_t>(data.size() - written, 64 * 1024)
            );
            if (!WriteFile(input_, data.data() + written, remaining, &count, nullptr) ||
                count == 0) return false;
            written += count;
        }
        return true;
    }

    bool readLine(std::string& line, std::string& error)
    {
        constexpr DWORD timeoutMs = 5 * 60 * 1000;
        const ULONGLONG startTime = GetTickCount64();
        for (;;) {
            const std::size_t newline = pendingOutput_.find('\n');
            if (newline != std::string::npos) {
                line = pendingOutput_.substr(0, newline);
                pendingOutput_.erase(0, newline + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                return true;
            }

            DWORD available = 0;
            if (!PeekNamedPipe(output_, nullptr, 0, nullptr, &available, nullptr)) {
                error = "Roblox Studio MCP closed its output pipe.";
                return false;
            }
            if (available > 0) {
                char buffer[8192];
                DWORD count = 0;
                const DWORD toRead = std::min<DWORD>(available, sizeof(buffer));
                if (!ReadFile(output_, buffer, toRead, &count, nullptr) || count == 0) {
                    error = "Could not read from Roblox Studio MCP.";
                    return false;
                }
                pendingOutput_.append(buffer, count);
                if (pendingOutput_.size() > kMaxResponseSize) {
                    error = "Roblox Studio MCP response exceeded the size limit.";
                    return false;
                }
                continue;
            }

            DWORD exitCode = 0;
            if (!GetExitCodeProcess(process_, &exitCode) || exitCode != STILL_ACTIVE) {
                error = "Roblox Studio MCP exited before returning a response.";
                return false;
            }
            if (GetTickCount64() - startTime >= timeoutMs) {
                error = "Timed out waiting for Roblox Studio MCP.";
                return false;
            }
            Sleep(10);
        }
    }

    bool exchange(const JsonValue& request, JsonValue& response, std::string& error)
    {
        if (!writeLine(serialize(request))) {
            error = "Could not send a request to Roblox Studio MCP.";
            return false;
        }
        std::string responseLine;
        if (!readLine(responseLine, error)) return false;
        if (!JsonParser(responseLine).parse(response) || !response.object()) {
            error = "Roblox Studio MCP returned malformed JSON.";
            return false;
        }
        return true;
    }

    void stop()
    {
        initialized_ = false;
        if (input_) {
            CloseHandle(input_);
            input_ = nullptr;
        }
        if (output_) {
            CloseHandle(output_);
            output_ = nullptr;
        }
        if (process_) {
            if (WaitForSingleObject(process_, 1000) == WAIT_TIMEOUT) {
                TerminateProcess(process_, 1);
                WaitForSingleObject(process_, 1000);
            }
            CloseHandle(process_);
            process_ = nullptr;
        }
        pendingOutput_.clear();
        tools_.clear();
        toolNames_.clear();
    }
#else
    bool start(std::string& error)
    {
        error = "Roblox Studio's bundled MCP launcher is currently supported on Windows only.";
        return false;
    }

    bool exchange(const JsonValue&, JsonValue&, std::string& error)
    {
        error = "Roblox Studio's bundled MCP launcher is currently supported on Windows only.";
        return false;
    }

    void stop() { initialized_ = false; }
#endif
};

RobloxStudioMcp gRobloxStudioMcp;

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
                    {"enum", JsonValue::Array{"roblox", "xire", "freyku", "ollama"}},
                    {"default", "roblox"},
                    {"description", "roblox gives Roblox/Luau-focused answers; xire and freyku select the corresponding Mythical model; ollama uses the local model backend."}
                })},
                {"localModel", makeObject({
                    {"type", "string"},
                    {"description", "Optional installed Ollama model name, used only when model is ollama. Defaults to the recommended local model."}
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

    tools.emplace_back(makeObject({
        {"name", "roblox_studio_status"},
        {"description", "Check which Roblox Studio instances are connected. Use this before claiming the AI is connected to Studio."},
        {"inputSchema", makeObject({
            {"type", "object"},
            {"properties", makeObject({})}
        })}
    }));

    for (const JsonValue& tool : gRobloxStudioMcp.tools()) {
        const std::string name = getString(tool.get("name"));
        if (name != "ask_mythical" &&
            name != "mythical_status" &&
            name != "roblox_studio_status") {
            tools.push_back(tool);
        }
    }

    return makeObject({{"tools", std::move(tools)}});
}

JsonValue processToolCall(const JsonValue& params)
{
    const std::string name = getString(params.get("name"));
    const JsonValue* arguments = params.get("arguments");

    if (name == "roblox_studio_status") {
        JsonValue result;
        if (!gRobloxStudioMcp.callTool("list_roblox_studios", JsonValue::Object{}, result)) {
            return textToolResult(gRobloxStudioMcp.lastError(), true);
        }
        return result;
    }

    if (name == "mythical_status") {
        if (arguments && !arguments->object()) {
            return textToolResult("Tool arguments must be a JSON object.", true);
        }
        const HttpResult response = bridgeRequest("/status");
        if (!response.success) return textToolResult(response.error, true);
        return textToolResult(response.body, false);
    }

    if (name == "ask_mythical") {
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
        if (model != "roblox" && model != "xire" && model != "freyku" && model != "ollama") {
            return textToolResult("model must be one of: roblox, xire, freyku, ollama.", true);
        }

        JsonValue::Object requestFields{
            {"model", model},
            {"message", message}
        };
        if (model == "ollama") {
            const JsonValue* localModel = arguments->get("localModel");
            if (localModel && !localModel->string()) {
                return textToolResult("localModel must be a string.", true);
            }
            if (localModel) requestFields.emplace("localModel", *localModel);
        }
        const std::string requestBody = serialize(JsonValue(std::move(requestFields)));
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

    if (gRobloxStudioMcp.hasTool(name)) {
        if (arguments && !arguments->object()) {
            return textToolResult("Roblox Studio tool arguments must be a JSON object.", true);
        }
        const JsonValue callArguments = arguments && arguments->object()
            ? *arguments
            : JsonValue(JsonValue::Object{});
        JsonValue result;
        if (!gRobloxStudioMcp.callTool(name, callArguments, result)) {
            return textToolResult(gRobloxStudioMcp.lastError(), true);
        }
        return result;
    }

    const std::string studioError = gRobloxStudioMcp.lastError();
    return textToolResult(
        studioError.empty() ? "Unknown tool: " + name : studioError,
        true
    );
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
            {"serverInfo", makeObject({{"name", "mythical-roblox-mcp"}, {"version", "1.0.0"}})},
            {"instructions", "Answer the user directly; do not greet or introduce yourself unless asked. For questions about the live Roblox Studio connection, call roblox_studio_status and base the answer on its result. Before Studio work, identify the intended instance with list_roblox_studios and use its returned studio_id for every Studio tool call; never guess or switch instances silently. For requested work, call the relevant Studio tools (such as script_read, multi_edit, execute_luau, search_game_tree, or start_stop_play), verify the result, and report only actions that actually succeeded. Apply edits explicitly requested by the user. Never claim access, execution, or changes without a successful tool result."}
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

bool hasStudioInstances(const JsonValue& value)
{
    if (const auto* studios = value.array()) {
        return !studios->empty();
    }

    if (!value.object()) return false;

    for (const char* key : {"studios", "instances", "data", "structuredContent"}) {
        const JsonValue* nested = value.get(key);
        if (nested && hasStudioInstances(*nested)) return true;
    }

    for (const char* key : {"studio_id", "studioId"}) {
        const JsonValue* id = value.get(key);
        if (id && id->string() && !id->string()->empty()) return true;
    }

    if (value.get("id") && value.get("name")) return true;

    const JsonValue* content = value.get("content");
    const auto* blocks = content ? content->array() : nullptr;
    if (!blocks) return false;

    for (const JsonValue& block : *blocks) {
        const std::string text = getString(block.get("text"));
        JsonValue parsed;
        if (!text.empty() && JsonParser(text).parse(parsed) &&
            hasStudioInstances(parsed)) {
            return true;
        }
    }

    return false;
}

std::string studioToolError(const JsonValue& result)
{
    const JsonValue* content = result.get("content");
    const auto* blocks = content ? content->array() : nullptr;
    if (blocks) {
        for (const JsonValue& block : *blocks) {
            const std::string text = getString(block.get("text"));
            if (!text.empty()) return text;
        }
    }

    return "Roblox Studio returned an error while checking its connection.";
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

int runStudioStatus(std::ostream& output)
{
    JsonValue result;

    if (!gRobloxStudioMcp.callTool(
            "list_roblox_studios",
            JsonValue::Object{},
            result)) {
        output << serialize(makeObject({
            {"success", false},
            {"error", gRobloxStudioMcp.lastError()}
        })) << '\n';
        return 1;
    }

    const JsonValue* isError = result.get("isError");
    if (isError && isError->boolean() && *isError->boolean()) {
        output << serialize(makeObject({
            {"success", false},
            {"error", studioToolError(result)}
        })) << '\n';
        return 1;
    }

    output << serialize(makeObject({
        {"success", true},
        {"connected", hasStudioInstances(result)}
    })) << '\n';
    return 0;
}

} // namespace mythical::roblox

int main(int argc, char* argv[])
{
    if (argc == 2 && std::string(argv[1]) == "--studio-status") {
        return mythical::roblox::runStudioStatus(std::cout);
    }

    return mythical::roblox::runMcpServer(std::cin, std::cout);
}