//=============================================================================
//
// Adventure Game Studio (AGS)
//
// Copyright (C) 1999-2011 Chris Jones and 2011-2026 various contributors
// The full list of copyright holders can be found in the Copyright.txt
// file, which is part of this source code distribution.
//
// The AGS source code is provided under the Artistic License 2.0.
// A copy of this license can be found in the file License.txt and at
// https://opensource.org/license/artistic-2-0/
//
//=============================================================================
//
// Class for writing plain text to the stream
//
//=============================================================================
#pragma once

#include <memory>

#include "util/stream.h"
#include "util/textwriter.h"

namespace AGS
{
namespace Common
{

class TextStreamWriter : public TextWriter
{
public:
    // TODO: replace Stream with StreamBase here, we don't need full Stream features
    TextStreamWriter(std::unique_ptr<Stream> &&stream) : _stream(std::move(stream)) {}
    TextStreamWriter(TextStreamWriter &&writer) = default;
    ~TextStreamWriter() override = default;

    std::unique_ptr<Stream> ReleaseStream() { return std::move(_stream); }

    bool IsValid() const override;
    bool EOS() const;

    void WriteChar(char c) override;
    // Without the null-terminator
    void WriteString(const String &str) override;
    void WriteLine(const String &str) override;
    // fmt is a printf format
    void WriteFormat(AGS_FORMAT_STRING_ARG const char *fmt, ...) override AGS_FORMAT_STRING_OBJECT(1);
    void WriteLineFormat(AGS_FORMAT_STRING_ARG const char *fmt, ...) override AGS_FORMAT_STRING_OBJECT(1);
    // "\r\n" on Windows, "\n" elsewhere
    void WriteLineBreak() override;

    void Flush() override;

private:
    std::unique_ptr<Stream> _stream;
    String _buf; // formatting string buffer
};

} // namespace Common
} // namespace AGS
