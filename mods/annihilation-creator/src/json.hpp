// A small strict JSON reader (RFC 8259 only) and writer, for the challenge files. No dependencies beyond the
// standard library.
//
// Strict on purpose: comments, trailing commas, single quotes, NaN/Infinity, leading zeros, raw control
// characters in strings, invalid UTF-8, trailing text and duplicate object keys are errors, each reported
// with its line and column (1-based; columns count characters). Nesting is limited to 64 levels, so
// hostile input cannot overflow the stack. A leading UTF-8 byte order mark is skipped.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace annihilation::json {

inline constexpr int kMaxDepth = 64;
inline constexpr std::size_t kMaxKeys = 1000;  // in one object

// "parse error at line 3, column 5: what went wrong".
class Error : public std::runtime_error {
public:
    Error(int line, int column, const std::string& what);
    int line() const { return line_; }
    int column() const { return column_; }

private:
    int line_, column_;
};

enum class Type { Null, Bool, Number, String, Array, Object };

struct Member;

class Value {
public:
    // Out of line: Member is incomplete here, and its vector's destructor must not be needed yet.
    Value();  // null
    Value(std::nullptr_t);
    Value(bool b);
    Value(double d);
    Value(std::int64_t n);
    Value(int n) : Value(static_cast<std::int64_t>(n)) {}
    Value(unsigned n) : Value(static_cast<std::int64_t>(n)) {}
    Value(std::string s);
    Value(const char* s) : Value(std::string(s)) {}
    Value(const Value&);
    Value(Value&&) noexcept;
    Value& operator=(const Value&);
    Value& operator=(Value&&) noexcept;
    ~Value();
    static Value array();
    static Value object();

    Type type() const { return type_; }
    bool is_null() const { return type_ == Type::Null; }
    bool is_bool() const { return type_ == Type::Bool; }
    bool is_number() const { return type_ == Type::Number; }
    bool is_string() const { return type_ == Type::String; }
    bool is_array() const { return type_ == Type::Array; }
    bool is_object() const { return type_ == Type::Object; }

    bool as_bool() const { return bool_; }
    double as_double() const { return number_; }
    // Whether the number was written without a fraction or exponent ("3", not "3.0" or "3e0").
    bool integer_text() const { return integer_text_; }
    // The number exactly, when it is a whole number that fits in 64 bits ("3.0" included).
    std::optional<std::int64_t> as_int64() const { return int_; }
    // A string's value; a number's text as written (or as the writer spells it).
    const std::string& text() const { return text_; }

    // Arrays and objects: the element count. Arrays: an element.
    std::size_t size() const;
    const Value& operator[](std::size_t i) const { return array_[i]; }
    const std::vector<Value>& elements() const { return array_; }
    // Objects: the members in file order, and lookup by key (nullptr when absent).
    const std::vector<Member>& members() const { return members_; }
    const Value* find(std::string_view key) const;
    bool contains(std::string_view key) const { return find(key) != nullptr; }
    // Lookup that must succeed (check with contains first).
    const Value& operator[](std::string_view key) const { return *find(key); }

    // Building (for writers): append to an array, add a member to an object.
    Value& push_back(Value v);
    Value& set(std::string key, Value v);

    // Where the value starts in the parsed text (0 for a built value).
    int line() const { return line_; }
    int column() const { return column_; }

private:
    friend class Parser;
    Type type_ = Type::Null;
    bool bool_ = false;
    bool integer_text_ = false;
    double number_ = 0;
    std::optional<std::int64_t> int_;
    std::string text_;
    std::vector<Value> array_;
    std::vector<Member> members_;
    int line_ = 0, column_ = 0;
};

struct Member {
    std::string key;
    Value value;
    int line = 0, column = 0;  // where the key starts
};

// The document in `text`; throws Error.
Value parse(std::string_view text);

// The value as JSON text: on one line without spaces when `indent` < 0, else one element a line, nested
// `indent` spaces deeper each level. Non-ASCII stays UTF-8; control characters are escaped.
std::string dump(const Value& v, int indent = -1);

}  // namespace annihilation::json
