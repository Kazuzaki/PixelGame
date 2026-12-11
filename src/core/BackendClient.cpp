#include "core/BackendClient.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace pixelgame::backend
{
namespace
{
#ifdef _WIN32
using InternetHandle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;

struct BackendUrl
{
    std::wstring host;
    std::wstring basePath;
    INTERNET_PORT port = 0;
    DWORD flags = 0;
};

std::wstring ToWide(const std::string& value)
{
    if (value.empty())
    {
        return {};
    }

    const int required = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), nullptr, 0);
    if (required <= 0)
    {
        throw std::runtime_error("Backend URL contains invalid UTF-8.");
    }

    std::wstring result(static_cast<std::size_t>(required), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                            static_cast<int>(value.size()), result.data(),
                            required) != required)
    {
        throw std::runtime_error("Could not convert backend URL to UTF-16.");
    }
    return result;
}

BackendUrl ParseBackendUrl()
{
    const char* configuredUrl = std::getenv("PIXELGAME_BACKEND_URL");
    const std::wstring url = ToWide(
        configuredUrl != nullptr && configuredUrl[0] != '\0'
            ? configuredUrl
            : "http://127.0.0.1:5000");
    std::vector<wchar_t> host(256);
    std::vector<wchar_t> path(2048);

    URL_COMPONENTS components{};
    components.dwStructSize = sizeof(components);
    components.lpszHostName = host.data();
    components.dwHostNameLength = static_cast<DWORD>(host.size());
    components.lpszUrlPath = path.data();
    components.dwUrlPathLength = static_cast<DWORD>(path.size());
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &components))
    {
        throw std::runtime_error("Invalid PIXELGAME_BACKEND_URL.");
    }
    if (components.nScheme != INTERNET_SCHEME_HTTP &&
        components.nScheme != INTERNET_SCHEME_HTTPS)
    {
        throw std::runtime_error(
            "PIXELGAME_BACKEND_URL must use HTTP or HTTPS.");
    }

    BackendUrl result;
    result.host.assign(components.lpszHostName, components.dwHostNameLength);
    result.basePath.assign(components.lpszUrlPath, components.dwUrlPathLength);
    while (!result.basePath.empty() && result.basePath.back() == L'/')
    {
        result.basePath.pop_back();
    }
    result.port = components.nPort;
    result.flags = components.nScheme == INTERNET_SCHEME_HTTPS
                       ? WINHTTP_FLAG_SECURE
                       : 0;
    if (result.host.empty())
    {
        throw std::runtime_error("PIXELGAME_BACKEND_URL has no host.");
    }
    return result;
}

std::string Request(const wchar_t* method, const wchar_t* endpoint,
                    const nlohmann::json* body, const std::string& token)
{
    const BackendUrl url = ParseBackendUrl();
    InternetHandle session(
        WinHttpOpen(L"PixelGame/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0),
        WinHttpCloseHandle);
    if (!session)
    {
        throw std::runtime_error("Could not initialize the backend connection.");
    }
    if (!WinHttpSetTimeouts(session.get(), 1500, 1500, 3000, 3000))
    {
        throw std::runtime_error("Could not configure backend timeouts.");
    }

    InternetHandle connection(
        WinHttpConnect(session.get(), url.host.c_str(), url.port, 0),
        WinHttpCloseHandle);
    if (!connection)
    {
        throw std::runtime_error("Could not connect to the PixelGame backend.");
    }

    const std::wstring requestPath = url.basePath + endpoint;
    InternetHandle request(
        WinHttpOpenRequest(connection.get(), method, requestPath.c_str(),
                           nullptr, WINHTTP_NO_REFERER,
                           WINHTTP_DEFAULT_ACCEPT_TYPES, url.flags),
        WinHttpCloseHandle);
    if (!request)
    {
        throw std::runtime_error("Could not create the backend request.");
    }

    std::wstring headers;
    if (body != nullptr)
    {
        headers += L"Content-Type: application/json\r\n";
    }
    if (!token.empty())
    {
        headers += L"Authorization: Bearer " + ToWide(token) + L"\r\n";
    }
    if (!headers.empty() &&
        !WinHttpAddRequestHeaders(request.get(), headers.c_str(),
                                  static_cast<DWORD>(headers.size()),
                                  WINHTTP_ADDREQ_FLAG_ADD))
    {
        throw std::runtime_error("Could not configure backend request headers.");
    }

    const std::string serialized = body != nullptr ? body->dump() : std::string{};
    if (serialized.size() > std::numeric_limits<DWORD>::max())
    {
        throw std::runtime_error("Backend request body is too large.");
    }
    const DWORD bodySize = static_cast<DWORD>(serialized.size());
    if (!WinHttpSendRequest(
            request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0,
            serialized.empty() ? WINHTTP_NO_REQUEST_DATA
                              : const_cast<char*>(serialized.data()),
            bodySize, bodySize, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr))
    {
        throw std::runtime_error("Backend request failed; check that the service is running.");
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    if (!WinHttpQueryHeaders(request.get(),
                             WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &statusCode,
                             &statusSize, WINHTTP_NO_HEADER_INDEX))
    {
        throw std::runtime_error("Could not read the backend response status.");
    }

    std::string response;
    DWORD available = 0;
    do
    {
        available = 0;
        if (!WinHttpQueryDataAvailable(request.get(), &available))
        {
            throw std::runtime_error("Could not read the backend response.");
        }
        if (available > 0)
        {
            const std::size_t offset = response.size();
            response.resize(offset + available);
            DWORD received = 0;
            if (!WinHttpReadData(request.get(), response.data() + offset,
                                 available, &received))
            {
                throw std::runtime_error("Could not read the backend response.");
            }
            response.resize(offset + received);
        }
    } while (available > 0);

    nlohmann::json result;
    try
    {
        result = nlohmann::json::parse(response);
    }
    catch (const nlohmann::json::parse_error&)
    {
        throw std::runtime_error("Backend returned an invalid JSON response.");
    }
    if (statusCode < 200 || statusCode >= 300)
    {
        const std::string detail =
            result.is_object()
                ? result.value("error", std::string("Unknown backend error."))
                : std::string("Unknown backend error.");
        throw std::runtime_error("Backend error (" +
                                 std::to_string(statusCode) + "): " + detail);
    }
    return result;
}

std::vector<unsigned char> DownloadHttpsPng(const std::string& sourceUrl)
{
    const std::wstring url = ToWide(sourceUrl);
    std::vector<wchar_t> host(256);
    std::vector<wchar_t> path(4096);
    std::vector<wchar_t> extra(2048);
    std::vector<wchar_t> username(256);
    std::vector<wchar_t> password(256);

    URL_COMPONENTS components{};
    components.dwStructSize = sizeof(components);
    components.lpszHostName = host.data();
    components.dwHostNameLength = static_cast<DWORD>(host.size());
    components.lpszUrlPath = path.data();
    components.dwUrlPathLength = static_cast<DWORD>(path.size());
    components.lpszExtraInfo = extra.data();
    components.dwExtraInfoLength = static_cast<DWORD>(extra.size());
    components.lpszUserName = username.data();
    components.dwUserNameLength = static_cast<DWORD>(username.size());
    components.lpszPassword = password.data();
    components.dwPasswordLength = static_cast<DWORD>(password.size());
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &components) ||
        components.nScheme != INTERNET_SCHEME_HTTPS ||
        components.dwUserNameLength != 0 || components.dwPasswordLength != 0)
    {
        throw std::runtime_error(
            "Graphics downloads require a valid HTTPS URL without embedded credentials.");
    }

    const std::wstring hostName(host.data(), components.dwHostNameLength);
    std::wstring requestPath(path.data(), components.dwUrlPathLength);
    if (requestPath.empty())
    {
        requestPath = L"/";
    }
    requestPath.append(extra.data(), components.dwExtraInfoLength);

    InternetHandle session(
        WinHttpOpen(L"PixelGame/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0),
        WinHttpCloseHandle);
    if (!session ||
        !WinHttpSetTimeouts(session.get(), 3000, 3000, 5000, 5000))
    {
        throw std::runtime_error("Could not initialize the image download.");
    }
    InternetHandle connection(
        WinHttpConnect(session.get(), hostName.c_str(), components.nPort, 0),
        WinHttpCloseHandle);
    if (!connection)
    {
        throw std::runtime_error("Could not connect to the image host.");
    }
    InternetHandle request(
        WinHttpOpenRequest(connection.get(), L"GET", requestPath.c_str(),
                           nullptr, WINHTTP_NO_REFERER,
                           WINHTTP_DEFAULT_ACCEPT_TYPES,
                           WINHTTP_FLAG_SECURE),
        WinHttpCloseHandle);
    DWORD disabledFeatures = WINHTTP_DISABLE_REDIRECTS;
    if (!request ||
        !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE,
                          &disabledFeatures, sizeof(disabledFeatures)) ||
        !WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr))
    {
        throw std::runtime_error("The image download request failed.");
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    if (!WinHttpQueryHeaders(request.get(),
                             WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &statusCode,
                             &statusSize, WINHTTP_NO_HEADER_INDEX) ||
        statusCode < 200 || statusCode >= 300)
    {
        throw std::runtime_error("The image host returned an unsuccessful response.");
    }

    constexpr std::size_t maximumImageBytes = 10U * 1024U * 1024U;
    std::vector<unsigned char> image;
    DWORD available = 0;
    do
    {
        available = 0;
        if (!WinHttpQueryDataAvailable(request.get(), &available))
        {
            throw std::runtime_error("Could not read the downloaded image.");
        }
        if (static_cast<std::size_t>(available) >
            maximumImageBytes - image.size())
        {
            throw std::runtime_error("Downloaded PNG exceeds the 10 MB limit.");
        }
        if (available > 0)
        {
            const std::size_t offset = image.size();
            image.resize(offset + available);
            DWORD received = 0;
            if (!WinHttpReadData(request.get(), image.data() + offset,
                                 available, &received))
            {
                throw std::runtime_error("Could not read the downloaded image.");
            }
            image.resize(offset + received);
        }
    } while (available > 0);

    constexpr std::array<unsigned char, 8> pngSignature{
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a};
    if (image.size() < pngSignature.size() ||
        !std::equal(pngSignature.begin(), pngSignature.end(), image.begin()))
    {
        throw std::runtime_error("The downloaded file is not a PNG image.");
    }
    if (image.size() < 24)
    {
        throw std::runtime_error("The downloaded PNG header is incomplete.");
    }
    const auto readDimension = [&image](std::size_t offset)
    {
        return (static_cast<std::uint32_t>(image[offset]) << 24U) |
               (static_cast<std::uint32_t>(image[offset + 1]) << 16U) |
               (static_cast<std::uint32_t>(image[offset + 2]) << 8U) |
               static_cast<std::uint32_t>(image[offset + 3]);
    };
    const std::uint32_t width = readDimension(16);
    const std::uint32_t height = readDimension(20);
    if (width == 0 || height == 0 || width > 2048 || height > 2048)
    {
        throw std::runtime_error(
            "PNG dimensions must be between 1 and 2048 pixels.");
    }
    return image;
}
#else
[[noreturn]] void UnsupportedPlatform()
{
    throw std::runtime_error(
        "Account services are currently supported on Windows builds only.");
}
#endif
} // namespace

nlohmann::json Register(const std::string& username, const std::string& password)
{
#ifdef _WIN32
    const nlohmann::json body{{"username", username}, {"password", password}};
    return nlohmann::json::parse(
        Request(L"POST", L"/api/auth/register", &body, {}));
#else
    static_cast<void>(username);
    static_cast<void>(password);
    UnsupportedPlatform();
#endif
}

nlohmann::json Login(const std::string& username, const std::string& password)
{
#ifdef _WIN32
    const nlohmann::json body{{"username", username}, {"password", password}};
    return nlohmann::json::parse(
        Request(L"POST", L"/api/auth/login", &body, {}));
#else
    static_cast<void>(username);
    static_cast<void>(password);
    UnsupportedPlatform();
#endif
}

nlohmann::json LoadSave(const std::string& token)
{
#ifdef _WIN32
    return nlohmann::json::parse(Request(L"GET", L"/api/save", nullptr, token));
#else
    static_cast<void>(token);
    UnsupportedPlatform();
#endif
}

void StoreSave(const std::string& token, const nlohmann::json& saveData)
{
#ifdef _WIN32
    const nlohmann::json body{{"saveData", saveData}};
    static_cast<void>(Request(L"POST", L"/api/save", &body, token));
#else
    static_cast<void>(token);
    static_cast<void>(saveData);
    UnsupportedPlatform();
#endif
}

nlohmann::json LoadGameBalance(const std::string& token)
{
#ifdef _WIN32
    return Request(L"GET", L"/api/game/balance", nullptr, token);
#else
    static_cast<void>(token);
    UnsupportedPlatform();
#endif
}

void StoreGameBalance(const std::string& token,
                      const nlohmann::json& gameBalance)
{
#ifdef _WIN32
    const nlohmann::json body{{"gameBalance", gameBalance}};
    static_cast<void>(Request(L"PUT", L"/api/admin/game-balance", &body, token));
#else
    static_cast<void>(token);
    static_cast<void>(gameBalance);
    UnsupportedPlatform();
#endif
}

std::vector<unsigned char> DownloadPng(const std::string& url)
{
#ifdef _WIN32
    return DownloadHttpsPng(url);
#else
    static_cast<void>(url);
    UnsupportedPlatform();
#endif
}
} // namespace pixelgame::backend
