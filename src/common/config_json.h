#pragma once

// The walk over codxe.json's tokens (Config::LoadFromJson): only the keys of the top-level object are read, and the
// value of any key is skipped whole, however deep it goes. Kept free of console types so it also compiles for a
// desktop host.

#include <cstddef>
#include <cwchar>

namespace config_json
{
enum Token
{
    TOKEN_OTHER = 0, // a separator or anything else the walk steps over
    TOKEN_BEGIN_OBJECT,
    TOKEN_END_OBJECT,
    TOKEN_BEGIN_ARRAY,
    TOKEN_END_ARRAY,
    TOKEN_FIELD_NAME,
    TOKEN_STRING,
    TOKEN_NUMBER,
    TOKEN_TRUE,
    TOKEN_FALSE,
    TOKEN_NULL,
};

const size_t KEY_CAPACITY = 128;
const size_t TEXT_CAPACITY = 256;

inline bool IsScalar(Token token)
{
    return token >= TOKEN_STRING && token <= TOKEN_NULL;
}

// Top-level keys a newer file may carry that this build reads nothing from; they are skipped without a warning.
inline bool IsReservedKey(const wchar_t *key)
{
    return std::wcscmp(key, L"schema") == 0 || std::wcscmp(key, L"content") == 0;
}

// The next token that is not a separator. False at the end of the text or on a read error.
template <class Reader> bool NextToken(Reader &reader, Token &token)
{
    do
    {
        if (!reader.Next(token))
            return false;
    } while (token == TOKEN_OTHER);
    return true;
}

// Reader:  bool Next(Token &token): the next token, false at the end or on an error;
//          void Value(wchar_t *buffer, size_t capacity): the current string, number or field name ("" when unread).
// Visitor: void Field(const wchar_t *key, Token token, const wchar_t *text): a top-level key and its value; for an
//          array or object value token is TOKEN_BEGIN_ARRAY or TOKEN_BEGIN_OBJECT and text is "";
//          void Item(const wchar_t *key, Token token, const wchar_t *text): a scalar directly inside a top-level array
//          value (scalars deeper down and every object's contents are skipped).
// Returns true when the top-level object was read to its end; what was read before an error has been passed on.
template <class Reader, class Visitor> bool ReadTopLevel(Reader &reader, Visitor &visitor)
{
    Token token;
    if (!NextToken(reader, token) || token != TOKEN_BEGIN_OBJECT)
        return false;
    wchar_t key[KEY_CAPACITY];
    wchar_t text[TEXT_CAPACITY];
    for (;;)
    {
        if (!NextToken(reader, token))
            return false;
        if (token == TOKEN_END_OBJECT)
            return true;
        if (token != TOKEN_FIELD_NAME)
            return false;
        key[0] = L'\0';
        reader.Value(key, KEY_CAPACITY);
        if (!NextToken(reader, token))
            return false;
        text[0] = L'\0';
        if (IsScalar(token))
        {
            if (token == TOKEN_STRING || token == TOKEN_NUMBER)
                reader.Value(text, TEXT_CAPACITY);
            visitor.Field(key, token, text);
            continue;
        }
        if (token != TOKEN_BEGIN_ARRAY && token != TOKEN_BEGIN_OBJECT)
            return false;
        visitor.Field(key, token, text);
        const bool array = token == TOKEN_BEGIN_ARRAY;
        int depth = 1;
        while (depth > 0)
        {
            if (!reader.Next(token))
                return false;
            if (token == TOKEN_BEGIN_ARRAY || token == TOKEN_BEGIN_OBJECT)
                ++depth;
            else if (token == TOKEN_END_ARRAY || token == TOKEN_END_OBJECT)
                --depth;
            else if (array && depth == 1 && IsScalar(token))
            {
                text[0] = L'\0';
                if (token == TOKEN_STRING || token == TOKEN_NUMBER)
                    reader.Value(text, TEXT_CAPACITY);
                visitor.Item(key, token, text);
            }
        }
    }
}
} // namespace config_json
