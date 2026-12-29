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
    if (!nonce.empty()) rules += "; script-src 'nonce-" + nonce + "'; style-src 'nonce-" + nonce + "'; font-src data:; img-src data:";
    return "HTTP/1.0 " + std::string(200 == code ? "200 OK" : 403 == code ? "403 Forbidden" : "404 Not Found") + "\r\nContent-Type: " + kind
        + "; charset=utf-8\r\nContent-Length: " + std::to_string(body.size()) + "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
          "Referrer-Policy: no-referrer\r\nCross-Origin-Resource-Policy: same-origin\r\nContent-Security-Policy: " + rules + "\r\nConnection: close\r\n\r\n" + body;
}

// --- the settings that the page may change ---

inline const std::vector<std::string> & PageSettings() {
    static const std::vector<std::string> keys = {
        "preset", "resolution", "msaa", "shadows", "textures", "particles", "occlusion", "shaders", "gear", "showFps",
        "bots", "autoReload", "mirror", "seated", "gunShots", "autoUpdate",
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

// --- what the last game wrote down ---

// Nothing in it that says who somebody is or where: no Windows name, no address, no password.
inline std::string CleanLine(const std::string & line) {
    std::string s = PlainLine(line);
    while (!s.empty() && ' ' == s[s.size() - 1]) s.resize(s.size() - 1);
    // C:\Users\Name\..., Z:\home\name\... and /home/name/...
    static const char * const homes[] = { "\\users\\", "/users/", "\\home\\", "/home/" };
    for (size_t k = 0; k < sizeof(homes) / sizeof(homes[0]); k++) {
        const std::string home = homes[k];
        for (size_t at = 0; std::string::npos != (at = LowerAscii(s).find(home, at)); ) {
            at += home.size();
            size_t end = at;
            while (end < s.size() && '\\' != s[end] && '/' != s[end] && '"' != s[end]) end++;
            s.replace(at, end - at, "...");
            at += 3;
        }
    }
    // Where it was going.
    const size_t to = s.find("+connect ");
    if (std::string::npos != to) { const size_t end = s.find(' ', to + 9); s.replace(to + 9, (std::string::npos == end ? s.size() : end) - to - 9, "(address)"); }
    // An IP address, with its port.
    for (size_t at = 0; at < s.size(); ) {
        const auto digit = [&s](size_t i) { return i < s.size() && s[i] >= '0' && s[i] <= '9'; };
        if (!digit(at) || (at > 0 && (digit(at - 1) || '.' == s[at - 1]))) { at++; continue; }
        size_t end = at;
        int parts = 0;
        for (;;) {
            size_t e = end;
            while (digit(e) && e - end < 4) e++;
            if (e == end || e - end > 3) { parts = 0; break; }
            parts++;
            end = e;
            if (4 == parts || end >= s.size() || '.' != s[end]) break;
            end++;
        }
        if (4 != parts || digit(end) || ('.' == (end < s.size() ? s[end] : 0) && digit(end + 1))) { while (digit(at) || (at < s.size() && '.' == s[at])) at++; continue; }
        if (end < s.size() && ':' == s[end] && digit(end + 1)) for (end++; digit(end); ) end++;
        s.replace(at, end - at, "(address)");
        at += 9;
    }
    return s;
}

// The mod's own lines out of CS2's console.log: how it began and how it ended.
inline std::vector<std::string> ModLines(const std::string & log) {
    const size_t first = 150, last = 250;
    std::vector<std::string> all;
    for (size_t p = 0; p < log.size(); ) {
        size_t e = log.find('\n', p);
        if (std::string::npos == e) e = log.size();
        const std::string line = log.substr(p, e - p);
        p = e + 1;
        const size_t at = line.find("AFXVR");
        if (std::string::npos != at) all.push_back(CleanLine(line.substr(at, 400)));
    }
    if (all.size() <= first + last) return all;
    std::vector<std::string> out(all.begin(), all.begin() + first);
    out.push_back("... " + std::to_string(all.size() - first - last) + " more ...");
    out.insert(out.end(), all.end() - last, all.end());
    return out;
}

// How fast the last game was, as the mod said it last; "" if it never did. The numbers behind the
// bar are for a report.
inline std::string LastSpeed(const std::string & log) {
    const std::string mark = "AFXVR: speed: ";
    const size_t at = log.rfind(mark);
    if (std::string::npos == at) return std::string();
    const std::string line = CleanLine(log.substr(at + mark.size(), log.find('\n', at) - at - mark.size()));
    return line.substr(0, line.find(" | "));
}

// Everything that is needed to find out what went wrong, to be pasted into a message.
inline std::string ReportText(const std::string & version, const std::string & madeFor, const std::string & installed, const std::string & system,
                              const std::string & settings, const std::vector<std::string> & said, const std::string & log) {
    std::string out = "CS2 in VR " + version + ", made for CS2 build " + madeFor + ". This CS2 is build " + (installed.empty() ? "unknown" : installed) + ". " + system + "\n\nSettings:";
    for (size_t p = 0; p < settings.size(); ) {
        size_t e = settings.find('\n', p);
        if (std::string::npos == e) e = settings.size();
        const std::string line = settings.substr(p, e - p);
        p = e + 1;
        if (line.empty() || 0 == line.compare(0, 7, "server=") || 0 == line.compare(0, 9, "menuSpot=")) continue;
        out += " " + CleanLine(line);
    }
    out += "\n\nThe last start:\n";
    for (size_t i = 0; i < said.size(); i++) if (std::string::npos == said[i].find("AFXVR") && 0 != said[i].compare(0, 7, "server ")) out += CleanLine(said[i]) + "\n";
    out += "\nFrom the game:\n";
    const std::vector<std::string> lines = ModLines(log);
    if (lines.empty()) out += "nothing\n";
    for (size_t i = 0; i < lines.size(); i++) out += lines[i] + "\n";
    return out;
}

} // namespace Cs2VrLauncher
