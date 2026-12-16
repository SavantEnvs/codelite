// Turns the fuzz input into a wxString without losing it. wxString::FromUTF8 returns an empty string
// for bytes that are not valid UTF-8, so such inputs would only ever reach the parsers as "". The IDE
// falls back to Latin-1 for text it cannot decode (e.g. gdb output is read with wxConvISO8859_1), so
// do the same: every byte string still reaches the parser.
#pragma once

#include <wx/string.h>
#include <wx/strconv.h>

#include <cstddef>
#include <cstdint>

inline wxString FuzzInputToWx(const uint8_t* data, size_t size)
{
    const char* p = reinterpret_cast<const char*>(data);
    wxString s = wxString::FromUTF8(p, size);
    if (s.empty() && size > 0) {
        s = wxString(p, wxConvISO8859_1, size);
    }
    return s;
}
