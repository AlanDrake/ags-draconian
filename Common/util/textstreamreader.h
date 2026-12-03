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
// Class for reading plain text from the stream
//
//=============================================================================
#pragma once

#include <memory>

#include "util/stream.h"
#include "util/textreader.h"

namespace AGS
{
namespace Common
{

class TextStreamReader : public TextReader
{
public:
    // TODO: use shared ptr
    TextStreamReader(std::unique_ptr<Stream> &&stream) : _stream(std::move(stream)) {}
    TextStreamReader(TextStreamReader &&reader) = default;
    ~TextStreamReader() override = default;

    std::unique_ptr<Stream> ReleaseStream() { return std::move(_stream); }

    bool IsValid() const override;
    bool EOS() const;

    char ReadChar() override;
    String ReadString(size_t length) override;
    // A line ends at '\n', and a '\r' before it is dropped. A line is cut at 5000000 characters, the rest of it is
    // skipped. The stream must support Seek (ReadLine reads ahead, then steps back to the end of the line).
    String ReadLine() override;
    String ReadAll() override;

private:
    std::unique_ptr<Stream> _stream;
};

} // namespace Common
} // namespace AGS
