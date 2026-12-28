#pragma once

// The starter's window, as far as it needs neither Windows nor a browser: what a page may ask,
// how that is read, and what it is answered. Window.inl does the sockets and the processes, and
// window/starter.py does the same on Linux. Tested in tests/test-window-logic.cpp.
//
// The page is on this PC and so is the program, but a browser also shows pages of other people.
// So nothing is answered without a key that only the one page has that this program opened.

#include <map>
#include <string>
#include <vector>
#include <stdlib.h>

#include "LauncherLogic.h"

namespace Cs2VrLauncher {

// --- JSON, as little of it as there is in use: one object of texts, whole numbers and yes or no ---

inline bool ReadFlatJson(const std::string & text, std::map<std::string, std::string> & out) {
    out.clear();
    size_t i = 0;
    const auto space = [&] { while (i < text.size() && (' ' == text[i] || '\t' == text[i] || '\r' == text[i] || '\n' == text[i])) i++; };
    const auto words = [&](std::string & to) {
        if (i >= text.size() || '"' != text[i]) return false;
        for (i++; i < text.size() && '"' != text[i]; i++) {
            const unsigned char c = (unsigned char)text[i];
            if (c < 32) return false;
            if ('\\' != c) { to += (char)c; continue; }
            if (++i >= text.size()) return false;
            switch (text[i]) {
            case '"': case '\\': case '/': to += text[i]; break;
            case 'n': to += '\n'; break;
            case 't': to += '\t'; break;
            default: return false;               // nothing that is asked for here needs the others
            }
        }
        if (i >= text.size()) return false;
        i++;
        return true;
    };
    space();
    if (i >= text.size() || '{' != text[i++]) return false;
    space();
    if (i < text.size() && '}' == text[i]) { i++; space(); return i == text.size(); }
    for (;;) {
        std::string key, value;
        space();
        if (!words(key) || out.size() >= 64) return false;
        space();
        if (i >= text.size() || ':' != text[i++]) return false;
        space();
        if (i < text.size() && '"' == text[i]) { if (!words(value)) return false; }
        else if (0 == text.compare(i, 4, "true")) { value = "1"; i += 4; }
        else if (0 == text.compare(i, 5, "false")) { value = "0"; i += 5; }
        else {
            const size_t from = i;
            if (i < text.size() && '-' == text[i]) i++;
            while (i < text.size() && text[i] >= '0' && text[i] <= '9' && i - from < 10) i++;
            value = text.substr(from, i - from);
            if (value.empty() || "-" == value) return false;
        }
        out[key] = value;
        space();
        if (i >= text.size()) return false;
        if (',' == text[i]) { i++; continue; }
        if ('}' != text[i++]) return false;
        space();
        return i == text.size();
    }
}

inline std::string JsonText(const std::string & s) {
    std::string out = "\"";
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char c = (unsigned char)s[i];
        if ('"' == c || '\\' == c) { out += '\\'; out += (char)c; }
        else if ('\n' == c) out += "\\n";
        else if (c < 32 || 127 == c) out += ' ';
        else out += (char)c;
    }
    return out + "\"";
}

// --- HTTP, as little of it ---

struct WebRequest {
    std::string method, path, body;
    std::map<std::string, std::string> headers;   // their names in small letters
};

// 1 when it is all there, 0 while some of it is missing, -1 for anything that is none.
inline int ReadRequest(const std::string & data, WebRequest & r) {
    const size_t end = data.find("\r\n\r\n");
    if (std::string::npos == end) return data.size() > 16384 ? -1 : 0;
    size_t at = data.find("\r\n");
    const std::string first = data.substr(0, at);
    const size_t a = first.find(' '), b = first.rfind(' ');
    if (std::string::npos == a || a == b || 0 != first.compare(b + 1, 7, "HTTP/1.")) return -1;
    r = WebRequest();
    r.method = first.substr(0, a);
    r.path = first.substr(a + 1, b - a - 1);
    while (at < end) {
        const size_t from = at + 2;
        at = data.find("\r\n", from);
        const std::string line = data.substr(from, at - from);
        const size_t colon = line.find(':');
        if (std::string::npos == colon || 0 == colon) return -1;
        std::string value = line.substr(colon + 1);
        while (!value.empty() && ' ' == value[0]) value.erase(0, 1);
        while (!value.empty() && ' ' == value[value.size() - 1]) value.erase(value.size() - 1);
        const std::string name = LowerAscii(line.substr(0, colon));
        if (r.headers.count(name)) return -1;
        r.headers[name] = value;
    }
    size_t length = 0;
    if (r.headers.count("transfer-encoding")) return -1;
    if (r.headers.count("content-length")) {
        const std::string & n = r.headers["content-length"];
        if (n.empty() || n.size() > 6 || std::string::npos != n.find_first_not_of("0123456789")) return -1;
        length = (size_t)atoi(n.c_str());
        if (length > 16384) return -1;
    }
    if (data.size() < end + 4 + length) return 0;
    r.body = data.substr(end + 4, length);
    return 1;
}

inline bool SameText(const std::string & a, const std::string & b) {         // as long for a near miss as for any other
    if (a.empty() || a.size() != b.size()) return false;
    unsigned char differs = 0;
    for (size_t i = 0; i < a.size(); i++) differs = (unsigned char)(differs | ((unsigned char)a[i] ^ (unsigned char)b[i]));
    return 0 == differs;
}

// Whether a request comes from the page itself, by what a browser says of it.
inline bool FromOurPage(const WebRequest & r, int port) {
    const std::string own = "127.0.0.1:" + std::to_string(port);
    const auto host = r.headers.find("host"), origin = r.headers.find("origin");
    return r.headers.end() != host && host->second == own && (r.headers.end() == origin || origin->second == "http://" + own);
}

inline std::string WebAnswer(int code, const std::string & kind, const std::string & body, const std::string & nonce) {
    std::string rules = "default-src 'none'; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'";
    if (!nonce.empty()) rules += "; script-src 'nonce-" + nonce + "'; style-src 'nonce-" + nonce + "'";
    return "HTTP/1.0 " + std::string(200 == code ? "200 OK" : 403 == code ? "403 Forbidden" : "404 Not Found") + "\r\nContent-Type: " + kind
        + "; charset=utf-8\r\nContent-Length: " + std::to_string(body.size()) + "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
          "Referrer-Policy: no-referrer\r\nCross-Origin-Resource-Policy: same-origin\r\nContent-Security-Policy: " + rules + "\r\nConnection: close\r\n\r\n" + body;
}

// --- the settings that the page may change ---

inline const std::vector<std::string> & PageSettings() {
    static const std::vector<std::string> keys = {
        "preset", "resolution", "msaa", "shadows", "textures", "particles", "occlusion", "shaders", "gear", "showFps",
        "bots", "autoReload", "mirror", "seated", "autoUpdate",
    };
    return keys;
}

// Takes over what is known and leaves the rest of the settings alone.
inline AfxVrSettings::Settings WithChoices(const AfxVrSettings::Settings & now, const std::map<std::string, std::string> & asked) {
    std::string text = AfxVrSettings::Serialize(now);
    for (size_t i = 0; i < PageSettings().size(); i++) {
        const auto it = asked.find(PageSettings()[i]);
        if (asked.end() != it && !it->second.empty() && std::string::npos == it->second.find_first_not_of("-0123456789")) text += it->first + "=" + it->second + "\n";
    }
    return AfxVrSettings::Parse(text);
}

// The words this program is started with to do what was pressed; none, and why, if that cannot be.
struct Press {
    std::vector<std::string> words;
    std::string password, why;
};
inline Press WordsFor(const std::map<std::string, std::string> & asked) {
    Press p;
    const auto get = [&asked](const char * key) { const auto it = asked.find(key); return asked.end() == it ? std::string() : it->second; };
    const std::string what = get("what");
    if ("menu" == what) { p.words.push_back("menu"); return p; }
    if ("join" == what) {
        ServerAddress address;
        if (!ParseServerAddress(get("server"), address)) p.why = "That does not look like a server address. It is like 192.168.1.20 or 192.168.1.20:27015.";
        else if (!IsPlainPassword(get("password"))) p.why = "The password can only have letters, digits, dots, dashes and underscores.";
        else { p.words = { "join", address.Text() }; p.password = get("password"); }
        return p;
    }
    if ("play" == what) {
        const GameMode * mode = FindGameMode(get("mode"));
        if (!mode || !IsPlainMapName(get("map"))) { p.why = "Pick a mode and a map first."; return p; }
        p.words = { "play", get("map"), "--mode", mode->name };
        if ("0" == get("bots")) p.words.push_back("--no-bots");
        return p;
    }
    p.why = "Pick what to start first.";
    return p;
}

} // namespace Cs2VrLauncher
