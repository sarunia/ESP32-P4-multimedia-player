#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include <cstddef>

namespace radio_services {
struct Station { std::string name, url; };
}

namespace radio_parse {
inline std::string trim(std::string text) {
    auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}
// Strip only a trailing bank/station annotation, not the actual station name.
inline std::string station_name(std::string name) {
    std::string lower = name;
    for (char &c : lower) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    const auto space = [](char c) { return c == ' ' || c == '\t'; };
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    for (size_t pos = lower.find("bank"); pos != std::string::npos;
         pos = lower.find("bank", pos + 4)) {
        if (pos && !space(lower[pos-1]) && lower[pos-1] != '|' && lower[pos-1] != '(' && lower[pos-1] != '[') continue;
        size_t i = pos + 4;
        if (i == lower.size() || !space(lower[i])) continue;
        while (i < lower.size() && space(lower[i])) ++i;
        size_t begin = i;
        while (i < lower.size() && digit(lower[i])) ++i;
        if (i == begin) continue;
        while (i < lower.size() && (space(lower[i]) || lower[i] == '-' || lower[i] == '|')) ++i;
        if (lower.compare(i, 6, "stacja") != 0) continue;
        i += 6;
        if (i == lower.size() || !space(lower[i])) continue;
        while (i < lower.size() && space(lower[i])) ++i;
        begin = i;
        while (i < lower.size() && digit(lower[i])) ++i;
        if (i == begin) continue;
        while (i < lower.size() && (space(lower[i]) || lower[i] == ')' || lower[i] == ']' || lower[i] == '|')) ++i;
        if (i != lower.size()) continue;
        auto clean = trim(name.substr(0, pos));
        while (!clean.empty() && (clean.back() == '|' || clean.back() == '(' || clean.back() == '[')) { clean.pop_back(); clean = trim(clean); }
        if (!clean.empty()) return clean;
    }
    return trim(name);
}
inline std::vector<radio_services::Station> bank(const std::string &body) {
    std::vector<radio_services::Station> result;
    size_t pos = 0;
    while (pos < body.size() && result.size() < 99) {
        size_t end = body.find('\n', pos);
        if (end == std::string::npos) end = body.size();
        std::string line = trim(body.substr(pos, end - pos));
        pos = end + 1;
        if (line.compare(0, 3, "\xEF\xBB\xBF") == 0) line = trim(line.substr(3));
        if (line.empty() || line[0] == '#') continue;
        size_t url_pos = std::min(line.find("http://"), line.find("https://"));
        if (url_pos == std::string::npos) continue;
        std::string name = trim(line.substr(0, url_pos));
        std::string url = trim(line.substr(url_pos));
        if (url.size() > 4096 || url.find_first_of(" \t\r\n") != std::string::npos) continue;
        result.push_back({name.empty() ? url : name, url});
    }
    return result;
}
inline bool icy_title(const std::string &block, std::string &artist, std::string &title) {
    size_t pos = block.find("StreamTitle='");
    if (pos == std::string::npos) return false;
    pos += 13;
    size_t end = block.find("';", pos);
    if (end == std::string::npos) return false;
    std::string value = trim(block.substr(pos, end - pos));
    size_t sep = value.find(" - ");
    artist = sep == std::string::npos ? "" : trim(value.substr(0, sep));
    title = sep == std::string::npos ? value : trim(value.substr(sep + 3));
    return true;
}
inline std::string between(const std::string &text, const std::string &begin, const std::string &end, size_t start = 0) {
    size_t a = text.find(begin, start);
    if (a == std::string::npos) return {};
    a += begin.size();
    size_t b = text.find(end, a);
    if (b == std::string::npos) return {};
    return text.substr(a, b - a);
}
inline void replace_all(std::string &text, const std::string &from, const std::string &to) {
    size_t p = 0;
    while ((p = text.find(from, p)) != std::string::npos) {
        text.replace(p, from.size(), to);
        p += to.size();
    }
}
inline void append_utf8(std::string &out, unsigned cp) {
    if (cp == 0 || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return;
    if (cp == 160 || cp == 8239 || cp == 8199) cp = 32;
    if (cp == 173 || cp == 8203 || cp == 65279) return;
    if (cp == 8211 || cp == 8212 || cp == 8722) cp = '-';
    if (cp == 8216 || cp == 8217) cp = 39;
    if (cp == 8220 || cp == 8221 || cp == 8222) cp = 34;
    if (cp < 128) out += static_cast<char>(cp);
    else if (cp < 2048) { out += static_cast<char>(0xc0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 63)); }
    else if (cp < 65536) { out += static_cast<char>(0xe0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 63)); out += static_cast<char>(0x80 | (cp & 63)); }
    else { out += static_cast<char>(0xf0 | (cp >> 18)); out += static_cast<char>(0x80 | ((cp >> 12) & 63)); out += static_cast<char>(0x80 | ((cp >> 6) & 63)); out += static_cast<char>(0x80 | (cp & 63)); }
}
inline unsigned html_entity(const std::string &name) {
    if (name.empty()) return 0;
    if (name[0] == '#') {
        size_t i = 1; unsigned base = 10, value = 0;
        if (i < name.size() && (name[i] == 'x' || name[i] == 'X')) { ++i; base = 16; }
        if (i == name.size()) return 0;
        for (; i < name.size(); ++i) {
            char c = name[i]; unsigned d = c >= '0' && c <= '9' ? c-'0' : c >= 'a' && c <= 'f' ? c-'a'+10 : c >= 'A' && c <= 'F' ? c-'A'+10 : 99;
            if (d >= base || value > (0x10ffff-d)/base) return 0;
            value = value*base+d;
        }
        return value;
    }
    static const struct { const char *name; unsigned cp; } table[] = {
        {"AElig", 198},
        {"Aacute", 193},
        {"Acirc", 194},
        {"Agrave", 192},
        {"Alpha", 913},
        {"Aogon", 260},
        {"Aring", 197},
        {"Atilde", 195},
        {"Auml", 196},
        {"Beta", 914},
        {"Cacute", 262},
        {"Ccedil", 199},
        {"Chi", 935},
        {"Dagger", 8225},
        {"Delta", 916},
        {"ETH", 208},
        {"Eacute", 201},
        {"Ecirc", 202},
        {"Egrave", 200},
        {"Eogon", 280},
        {"Epsilon", 917},
        {"Eta", 919},
        {"Euml", 203},
        {"Gamma", 915},
        {"Iacute", 205},
        {"Icirc", 206},
        {"Igrave", 204},
        {"Iota", 921},
        {"Iuml", 207},
        {"Kappa", 922},
        {"Lambda", 923},
        {"Lstrok", 321},
        {"Mu", 924},
        {"Nacute", 323},
        {"NewLine", 10},
        {"Ntilde", 209},
        {"Nu", 925},
        {"OElig", 338},
        {"Oacute", 211},
        {"Ocirc", 212},
        {"Ograve", 210},
        {"Omega", 937},
        {"Omicron", 927},
        {"Oslash", 216},
        {"Otilde", 213},
        {"Ouml", 214},
        {"Phi", 934},
        {"Pi", 928},
        {"Prime", 8243},
        {"Psi", 936},
        {"Rho", 929},
        {"Sacute", 346},
        {"Scaron", 352},
        {"Sigma", 931},
        {"THORN", 222},
        {"Tab", 9},
        {"Tau", 932},
        {"Theta", 920},
        {"Uacute", 218},
        {"Ucirc", 219},
        {"Ugrave", 217},
        {"Upsilon", 933},
        {"Uuml", 220},
        {"Xi", 926},
        {"Yacute", 221},
        {"Yuml", 376},
        {"Zacute", 377},
        {"Zdot", 379},
        {"Zeta", 918},
        {"aacute", 225},
        {"acirc", 226},
        {"acute", 180},
        {"aelig", 230},
        {"agrave", 224},
        {"alefsym", 8501},
        {"alpha", 945},
        {"amp", 38},
        {"and", 8743},
        {"ang", 8736},
        {"aogon", 261},
        {"apos", 39},
        {"aring", 229},
        {"asymp", 8776},
        {"atilde", 227},
        {"auml", 228},
        {"bdquo", 8222},
        {"beta", 946},
        {"brvbar", 166},
        {"bull", 8226},
        {"cacute", 263},
        {"cap", 8745},
        {"ccedil", 231},
        {"cedil", 184},
        {"cent", 162},
        {"chi", 967},
        {"circ", 710},
        {"clubs", 9827},
        {"cong", 8773},
        {"copy", 169},
        {"crarr", 8629},
        {"cup", 8746},
        {"curren", 164},
        {"dArr", 8659},
        {"dagger", 8224},
        {"darr", 8595},
        {"deg", 176},
        {"delta", 948},
        {"diams", 9830},
        {"divide", 247},
        {"eacute", 233},
        {"ecirc", 234},
        {"egrave", 232},
        {"empty", 8709},
        {"emsp", 8195},
        {"ensp", 8194},
        {"eogon", 281},
        {"epsilon", 949},
        {"equiv", 8801},
        {"eta", 951},
        {"eth", 240},
        {"euml", 235},
        {"euro", 8364},
        {"exist", 8707},
        {"fnof", 402},
        {"forall", 8704},
        {"frac12", 189},
        {"frac14", 188},
        {"frac34", 190},
        {"frasl", 8260},
        {"gamma", 947},
        {"ge", 8805},
        {"gt", 62},
        {"hArr", 8660},
        {"harr", 8596},
        {"hearts", 9829},
        {"hellip", 8230},
        {"iacute", 237},
        {"icirc", 238},
        {"iexcl", 161},
        {"igrave", 236},
        {"image", 8465},
        {"infin", 8734},
        {"int", 8747},
        {"iota", 953},
        {"iquest", 191},
        {"isin", 8712},
        {"iuml", 239},
        {"kappa", 954},
        {"lArr", 8656},
        {"lambda", 955},
        {"lang", 9001},
        {"laquo", 171},
        {"larr", 8592},
        {"lceil", 8968},
        {"ldquo", 8220},
        {"le", 8804},
        {"lfloor", 8970},
        {"lowast", 8727},
        {"loz", 9674},
        {"lrm", 8206},
        {"lsaquo", 8249},
        {"lsquo", 8216},
        {"lstrok", 322},
        {"lt", 60},
        {"macr", 175},
        {"mdash", 8212},
        {"micro", 181},
        {"middot", 183},
        {"minus", 8722},
        {"mu", 956},
        {"nabla", 8711},
        {"nacute", 324},
        {"nbsp", 160},
        {"ndash", 8211},
        {"ne", 8800},
        {"ni", 8715},
        {"not", 172},
        {"notin", 8713},
        {"nsub", 8836},
        {"ntilde", 241},
        {"nu", 957},
        {"oacute", 243},
        {"ocirc", 244},
        {"oelig", 339},
        {"ograve", 242},
        {"oline", 8254},
        {"omega", 969},
        {"omicron", 959},
        {"oplus", 8853},
        {"or", 8744},
        {"ordf", 170},
        {"ordm", 186},
        {"oslash", 248},
        {"otilde", 245},
        {"otimes", 8855},
        {"ouml", 246},
        {"para", 182},
        {"part", 8706},
        {"permil", 8240},
        {"perp", 8869},
        {"phi", 966},
        {"pi", 960},
        {"piv", 982},
        {"plusmn", 177},
        {"pound", 163},
        {"prime", 8242},
        {"prod", 8719},
        {"prop", 8733},
        {"psi", 968},
        {"quot", 34},
        {"rArr", 8658},
        {"radic", 8730},
        {"rang", 9002},
        {"raquo", 187},
        {"rarr", 8594},
        {"rceil", 8969},
        {"rdquo", 8221},
        {"real", 8476},
        {"reg", 174},
        {"rfloor", 8971},
        {"rho", 961},
        {"rlm", 8207},
        {"rsaquo", 8250},
        {"rsquo", 8217},
        {"sacute", 347},
        {"sbquo", 8218},
        {"scaron", 353},
        {"sdot", 8901},
        {"sect", 167},
        {"shy", 173},
        {"sigma", 963},
        {"sigmaf", 962},
        {"sim", 8764},
        {"spades", 9824},
        {"sub", 8834},
        {"sube", 8838},
        {"sum", 8721},
        {"sup", 8835},
        {"sup1", 185},
        {"sup2", 178},
        {"sup3", 179},
        {"supe", 8839},
        {"szlig", 223},
        {"tau", 964},
        {"there4", 8756},
        {"theta", 952},
        {"thetasym", 977},
        {"thinsp", 8201},
        {"thorn", 254},
        {"tilde", 732},
        {"times", 215},
        {"trade", 8482},
        {"uArr", 8657},
        {"uacute", 250},
        {"uarr", 8593},
        {"ucirc", 251},
        {"ugrave", 249},
        {"uml", 168},
        {"upsih", 978},
        {"upsilon", 965},
        {"uuml", 252},
        {"weierp", 8472},
        {"xi", 958},
        {"yacute", 253},
        {"yen", 165},
        {"yuml", 255},
        {"zacute", 378},
        {"zdot", 380},
        {"zeta", 950},
        {"zwj", 8205},
        {"zwnj", 8204}
    };
    for (const auto &item : table) if (name == item.name) return item.cp;
    return 0;
}
inline std::string html_lower(std::string text) {
    for (char &c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a'-'A'));
    return text;
}
inline size_t html_tag_end(const std::string &html, size_t start) {
    char quote = 0;
    for (size_t i = start; i < html.size(); ++i) {
        char c = html[i];
        if (quote) { if (c == quote) quote = 0; }
        else if (c == '\'' || c == '"') quote = c;
        else if (c == '>') return i;
    }
    return std::string::npos;
}
inline std::string html_text(const std::string &html) {
    std::string text;
    const auto lower = html_lower(html);
    for (size_t i = 0; i < html.size();) {
        if (html.compare(i, 4, "<!--") == 0) {
            auto end = html.find("-->", i+4);
            if (end == std::string::npos) break;
            i = end+3; continue;
        }
        if (html[i] == '<') {
            auto end = html_tag_end(html, i+1);
            if (end == std::string::npos) break;
            size_t start = i+1;
            while (start < end && (html[start]==' ' || html[start]=='\t')) ++start;
            size_t stop = start;
            while (stop < end && ((lower[stop]>='a' && lower[stop]<='z') || lower[stop]=='-' || (lower[stop]>='0' && lower[stop]<='9'))) ++stop;
            auto tag = lower.substr(start,stop-start);
            if (tag=="script" || tag=="style" || tag=="svg" || tag=="template" || tag=="noscript") {
                auto close = lower.find("</"+tag, end+1);
                if (close == std::string::npos) break;
                end = html_tag_end(html,close+2);
                if (end == std::string::npos) break;
            }
            // Preserve inline text; separate block elements and line breaks.
            if (tag=="br" || tag=="p" || tag=="li" || tag=="div" || tag=="dd" || tag=="dt" || lower.compare(start,3,"/li")==0 || lower.compare(start,2,"/p")==0 || lower.compare(start,4,"/div")==0) text += ' ';
            i = end+1; continue;
        }
        if (html[i] == '&') {
            size_t end = html.find(';',i+1);
            if (end != std::string::npos && end-i <= 40) {
                auto name = html.substr(i+1,end-i-1);
                if (!name.empty() && name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789#") == std::string::npos) {
                    unsigned cp = html_entity(name);
                    if (cp) append_utf8(text,cp);
                    i=end+1; continue; // suppress unknown entity, not its literal spelling
                }
            }
        }
        if (html[i] != '>') text += html[i]; // also discard dangling tag delimiter
        ++i;
    }
    replace_all(text,"\xc2\xa0"," ");
    replace_all(text,"\xe2\x80\xaf"," ");
    replace_all(text,"\xe2\x80\x8b","");
    std::string compact;
    for (unsigned char c : text) {
        if (c <= 32 || c == 127) {
            if (!compact.empty() && compact.back() != ' ') compact += ' ';
        } else compact += static_cast<char>(c);
    }
    return trim(compact);
}
inline std::string namedays(const std::string &html) {
    return html_text(between(html, "<p class=\"nameday-groups\">", "</p>"));
}
}
