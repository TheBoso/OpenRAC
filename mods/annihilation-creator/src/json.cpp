#include "json.hpp"

#include <charconv>
#include <cmath>
#include <cstdio>

namespace annihilation::json {

Error::Error(int line, int column, const std::string& what)
    : std::runtime_error("parse error at line " + std::to_string(line) + ", column " + std::to_string(column) +
                         ": " + what),
      line_(line), column_(column) {}

Value::Value() = default;
Value::Value(std::nullptr_t) {}
Value::Value(bool b) : type_(Type::Bool), bool_(b) {}
Value::Value(std::string s) : type_(Type::String), text_(std::move(s)) {}
Value::Value(const Value&) = default;
Value::Value(Value&&) noexcept = default;
Value& Value::operator=(const Value&) = default;
Value& Value::operator=(Value&&) noexcept = default;
Value::~Value() = default;

Value::Value(double d) : type_(Type::Number), number_(d) {
    if (std::isfinite(d) && std::floor(d) == d && std::fabs(d) < 9.2e18) int_ = static_cast<std::int64_t>(d);
    char buf[32];
    // As few digits as say it.
    for (int digits = 6; digits <= 17; ++digits) {
        std::snprintf(buf, sizeof buf, "%.*g", digits, d);
        if (std::strtod(buf, nullptr) == d) break;
    }
    text_ = buf;
}

Value::Value(std::int64_t n)
    : type_(Type::Number), integer_text_(true), number_(static_cast<double>(n)), int_(n), text_(std::to_string(n)) {}

Value Value::array() {
    Value v;
    v.type_ = Type::Array;
    return v;
}

Value Value::object() {
    Value v;
    v.type_ = Type::Object;
    return v;
}

std::size_t Value::size() const { return type_ == Type::Array ? array_.size() : members_.size(); }

const Value* Value::find(std::string_view key) const {
    for (const Member& m : members_) {
        if (m.key == key) return &m.value;
    }
    return nullptr;
}

Value& Value::push_back(Value v) {
    array_.push_back(std::move(v));
    return array_.back();
}

Value& Value::set(std::string key, Value v) {
    members_.push_back(Member{std::move(key), std::move(v)});
    return members_.back().value;
}

class Parser {
public:
    explicit Parser(std::string_view text) : s_(text) {
        if (s_.substr(0, 3) == "\xEF\xBB\xBF") pos_ = line_start_ = 3;
    }

    Value document() {
        skip_space();
        if (pos_ == s_.size()) fail("the document is empty");
        Value v = value(0);
        skip_space();
        if (pos_ != s_.size()) fail("unexpected " + shown_char() + " after the end of the document");
        return v;
    }

private:
    std::string_view s_;
    std::size_t pos_ = 0, line_start_ = 0;
    int line_ = 1;
    // Where the last column asked for was, so that a long line is counted once.
    mutable std::size_t counted_line_ = 0, counted_to_ = 0;
    mutable int counted_ = 0;

    int column_at(std::size_t at) const {
        if (counted_line_ != line_start_ || at < counted_to_) {
            counted_line_ = counted_to_ = line_start_;
            counted_ = 0;
        }
        // Characters, not bytes: UTF-8 continuation bytes do not count.
        for (; counted_to_ < at && counted_to_ < s_.size(); ++counted_to_) counted_ += (s_[counted_to_] & 0xC0) != 0x80;
        return counted_ + 1;
    }
    [[noreturn]] void fail_at(std::size_t at, const std::string& what) const {
        throw Error(line_, column_at(at), what);
    }
    [[noreturn]] void fail(const std::string& what) const { fail_at(pos_, what); }

    char peek() const { return pos_ < s_.size() ? s_[pos_] : '\0'; }
    bool at_end() const { return pos_ >= s_.size(); }

    std::string shown_char() const {
        const unsigned char c = static_cast<unsigned char>(peek());
        if (c >= 0x20 && c < 0x7F) return std::string("'") + static_cast<char>(c) + "'";
        char buf[8];
        std::snprintf(buf, sizeof buf, "0x%02X", c);
        return std::string("byte ") + buf;
    }

    void skip_space() {
        for (; !at_end(); ++pos_) {
            const char c = s_[pos_];
            if (c == '\n') {
                ++line_;
                line_start_ = pos_ + 1;
            } else if (c == '/' && pos_ + 1 < s_.size() && (s_[pos_ + 1] == '/' || s_[pos_ + 1] == '*')) {
                fail("comments are not allowed in JSON");
            } else if (c != ' ' && c != '\t' && c != '\r') {
                return;
            }
        }
    }

    void expect_more() const {
        if (at_end()) fail("unexpected end of the document");
    }

    Value value(int depth) {
        expect_more();
        const int line = line_, column = column_at(pos_);  // before a container moves to its last line
        Value v;
        switch (peek()) {
            case '{': v = object(depth + 1); break;
            case '[': v = array(depth + 1); break;
            case '"': v = Value(string()); break;
            case '\'': fail("strings take double quotes in JSON, not single ones");
            default:
                if (peek() == '-' || (peek() >= '0' && peek() <= '9')) v = number();
                else v = word();
        }
        v.line_ = line;
        v.column_ = column;
        return v;
    }

    Value object(int depth) {
        if (depth > kMaxDepth) fail("nested deeper than " + std::to_string(kMaxDepth) + " levels");
        Value v = Value::object();
        ++pos_;
        skip_space();
        if (peek() == '}') {
            ++pos_;
            return v;
        }
        for (;;) {
            expect_more();
            if (peek() == '\'') fail("keys take double quotes in JSON, not single ones");
            if (peek() != '"') fail("expected a key in double quotes, found " + shown_char());
            Member m;
            m.line = line_;
            m.column = column_at(pos_);
            m.key = string();
            if (v.members_.size() == kMaxKeys) fail("more than " + std::to_string(kMaxKeys) + " keys in one object");
            for (const Member& other : v.members_) {
                if (other.key == m.key) {
                    throw Error(m.line, m.column, "duplicate key \"" + m.key + "\" (also at line " +
                                                      std::to_string(other.line) + ", column " +
                                                      std::to_string(other.column) + ")");
                }
            }
            skip_space();
            expect_more();
            if (peek() != ':') fail("expected ':' after the key, found " + shown_char());
            ++pos_;
            skip_space();
            m.value = value(depth);
            v.members_.push_back(std::move(m));
            skip_space();
            expect_more();
            if (peek() == '}') {
                ++pos_;
                return v;
            }
            if (peek() != ',') fail("expected ',' or '}', found " + shown_char());
            ++pos_;
            skip_space();
            if (peek() == '}') fail("a trailing comma is not allowed in JSON");
        }
    }

    Value array(int depth) {
        if (depth > kMaxDepth) fail("nested deeper than " + std::to_string(kMaxDepth) + " levels");
        Value v = Value::array();
        ++pos_;
        skip_space();
        if (peek() == ']') {
            ++pos_;
            return v;
        }
        for (;;) {
            v.array_.push_back(value(depth));
            skip_space();
            expect_more();
            if (peek() == ']') {
                ++pos_;
                return v;
            }
            if (peek() != ',') fail("expected ',' or ']', found " + shown_char());
            ++pos_;
            skip_space();
            if (peek() == ']') fail("a trailing comma is not allowed in JSON");
        }
    }

    Value word() {
        std::size_t end = pos_;
        while (end < s_.size() && ((s_[end] >= 'a' && s_[end] <= 'z') || (s_[end] >= 'A' && s_[end] <= 'Z'))) ++end;
        const std::string_view w = s_.substr(pos_, end - pos_);
        if (w.empty()) fail("unexpected " + shown_char());
        Value v;
        if (w == "true") v = Value(true);
        else if (w == "false") v = Value(false);
        else if (w == "null") v = Value();
        else if (w == "NaN" || w == "Infinity") fail("NaN and Infinity are not numbers in JSON");
        else fail("unexpected word '" + std::string(w) + "' (strings take double quotes)");
        pos_ = end;
        return v;
    }

    Value number() {
        const std::size_t start = pos_;
        const auto digits = [&] {
            const std::size_t from = pos_;
            while (!at_end() && peek() >= '0' && peek() <= '9') ++pos_;
            return pos_ - from;
        };
        if (peek() == '-') ++pos_;
        if (s_.substr(pos_, 8) == "Infinity") fail_at(start, "NaN and Infinity are not numbers in JSON");
        if (peek() == '0' && pos_ + 1 < s_.size() && s_[pos_ + 1] >= '0' && s_[pos_ + 1] <= '9') {
            fail_at(start, "a number cannot start with 0 (no leading zeros in JSON)");
        }
        if (digits() == 0) fail("expected a digit, found " + shown_char());
        bool integer = true;
        if (peek() == '.') {
            ++pos_;
            integer = false;
            if (digits() == 0) fail("expected a digit after '.', found " + shown_char());
        }
        if (peek() == 'e' || peek() == 'E') {
            ++pos_;
            integer = false;
            if (peek() == '+' || peek() == '-') ++pos_;
            if (digits() == 0) fail("expected a digit in the exponent, found " + shown_char());
        }
        const std::string_view t = s_.substr(start, pos_ - start);
        double d = 0;
        if (std::from_chars(t.data(), t.data() + t.size(), d).ec != std::errc() || !std::isfinite(d)) {
            // Out of range: too close to 0 (a negative exponent, or none and only 0 before the '.') reads as 0.
            const std::size_t e = t.find_first_of("eE");
            const bool tiny = e != std::string_view::npos
                                  ? t[e + 1] == '-'
                                  : t.substr(0, t.find('.')).find_first_of("123456789") == std::string_view::npos;
            if (!tiny) fail_at(start, "the number " + std::string(t) + " is too large");
            d = t[0] == '-' ? -0.0 : 0.0;
        }
        Value v(d);
        v.integer_text_ = integer;
        v.text_ = std::string(t);
        std::int64_t n = 0;
        if (integer && std::from_chars(t.data(), t.data() + t.size(), n).ec == std::errc()) v.int_ = n;
        return v;
    }

    unsigned hex4() {
        if (s_.size() - pos_ < 4) fail_at(pos_ - 2, "\\u takes four hex digits");
        unsigned u = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s_[pos_ + static_cast<std::size_t>(i)];
            const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                        : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (d < 0) fail_at(pos_ - 2, "\\u takes four hex digits");
            u = u * 16 + static_cast<unsigned>(d);
        }
        pos_ += 4;
        return u;
    }

    static void utf8(std::string& out, unsigned u) {
        if (u < 0x80) {
            out += static_cast<char>(u);
        } else if (u < 0x800) {
            out += static_cast<char>(0xC0 | (u >> 6));
            out += static_cast<char>(0x80 | (u & 0x3F));
        } else if (u < 0x10000) {
            out += static_cast<char>(0xE0 | (u >> 12));
            out += static_cast<char>(0x80 | ((u >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (u & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (u >> 18));
            out += static_cast<char>(0x80 | ((u >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((u >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (u & 0x3F));
        }
    }

    // One UTF-8 character at pos_ (not ASCII), checked: no overlong forms, no surrogates, at most U+10FFFF.
    void copy_utf8(std::string& out) {
        const auto b = [&](std::size_t i) { return static_cast<unsigned char>(s_[i]); };
        const unsigned c = b(pos_);
        const std::size_t n = c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 0;
        bool ok = n != 0 && pos_ + n <= s_.size();
        for (std::size_t i = 1; ok && i < n; ++i) ok = (b(pos_ + i) & 0xC0) == 0x80;
        if (ok && n == 3) {
            const unsigned c1 = b(pos_ + 1);
            ok = !(c == 0xE0 && c1 < 0xA0) && !(c == 0xED && c1 >= 0xA0);  // overlong; a surrogate
        } else if (ok && n == 4) {
            const unsigned c1 = b(pos_ + 1);
            ok = !(c == 0xF0 && c1 < 0x90) && !(c == 0xF4 && c1 >= 0x90);  // overlong; past U+10FFFF
        }
        if (!ok) fail("invalid UTF-8 in a string");
        out.append(s_.substr(pos_, n));
        pos_ += n;
    }

    std::string string() {
        const std::size_t open = pos_++;
        std::string out;
        for (;;) {
            if (at_end()) fail_at(open, "the string is never closed");
            const unsigned char c = static_cast<unsigned char>(peek());
            if (c == '"') {
                ++pos_;
                return out;
            }
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "0x%02X", c);
                fail(std::string("a control character (") + buf + ") in a string; write it as an escape" +
                     (c == '\n' ? " (or is the string never closed?)" : ""));
            }
            if (c >= 0x80) {
                copy_utf8(out);
                continue;
            }
            ++pos_;
            if (c != '\\') {
                out += static_cast<char>(c);
                continue;
            }
            if (at_end()) fail_at(open, "the string is never closed");
            const char e = s_[pos_++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    const std::size_t at = pos_ - 2;
                    unsigned u = hex4();
                    if (u >= 0xDC00 && u <= 0xDFFF) fail_at(at, "a lone low surrogate (\\u" + hex(u) + ")");
                    if (u >= 0xD800 && u <= 0xDBFF) {
                        if (s_.substr(pos_, 2) != "\\u") fail_at(at, "a lone high surrogate (\\u" + hex(u) + ")");
                        pos_ += 2;
                        const unsigned lo = hex4();
                        if (lo < 0xDC00 || lo > 0xDFFF) fail_at(at, "a lone high surrogate (\\u" + hex(u) + ")");
                        u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(out, u);
                    break;
                }
                default:
                    pos_ -= 2;
                    fail(std::string("an invalid escape \\") +
                         (e >= 0x20 && e < 0x7F ? std::string(1, e) : std::string("?")));
            }
        }
    }

    static std::string hex(unsigned u) {
        char buf[8];
        std::snprintf(buf, sizeof buf, "%04X", u);
        return buf;
    }
};

Value parse(std::string_view text) { return Parser(text).document(); }

namespace {

void dump_string(std::string& out, const std::string& s) {
    out += '"';
    for (const char ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04X", c);
                    out += buf;
                } else {
                    out += ch;
                }
        }
    }
    out += '"';
}

void dump_to(std::string& out, const Value& v, int indent, int level) {
    const auto newline = [&](int at) {
        if (indent < 0) return;
        out += '\n';
        out.append(static_cast<std::size_t>(indent * at), ' ');
    };
    switch (v.type()) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += v.as_bool() ? "true" : "false"; break;
        case Type::Number: out += v.text(); break;
        case Type::String: dump_string(out, v.text()); break;
        case Type::Array: {
            // Of numbers alone, a place for one, on a line of its own.
            bool numbers = v.size() > 0;
            for (std::size_t i = 0; i < v.size(); ++i) numbers = numbers && v[i].type() == Type::Number;
            out += '[';
            for (std::size_t i = 0; numbers && i < v.size(); ++i) {
                if (i) out += indent < 0 ? "," : ", ";
                out += v[i].text();
            }
            if (numbers) {
                out += ']';
                break;
            }
            for (std::size_t i = 0; i < v.size(); ++i) {
                if (i) out += ',';
                newline(level + 1);
                dump_to(out, v[i], indent, level + 1);
            }
            if (v.size()) newline(level);
            out += ']';
            break;
        }
        case Type::Object:
            out += '{';
            for (std::size_t i = 0; i < v.size(); ++i) {
                if (i) out += ',';
                newline(level + 1);
                dump_string(out, v.members()[i].key);
                out += indent < 0 ? ":" : ": ";
                dump_to(out, v.members()[i].value, indent, level + 1);
            }
            if (v.size()) newline(level);
            out += '}';
            break;
    }
}

}  // namespace

std::string dump(const Value& v, int indent) {
    std::string out;
    dump_to(out, v, indent, 0);
    return out;
}

}  // namespace annihilation::json
