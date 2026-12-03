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
// Graphics driver exception class
//
//=============================================================================
#pragma once

#include "util/string.h"

namespace AGS
{
namespace Engine
{

class Ali3DException
{
public:
    Ali3DException(const AGS::Common::String &message) : Message(message) {}

    const AGS::Common::String Message;
};

class Ali3DFullscreenLostException : public Ali3DException
{
public:
    Ali3DFullscreenLostException() : Ali3DException("Direct3D device is lost") {}
};

// The device was made again after it was removed: every texture is empty, the frame was not drawn
class Ali3DDeviceResetException : public Ali3DException
{
public:
    Ali3DDeviceResetException() : Ali3DException("the graphics device was made again, its textures are empty") {}
};

} // namespace Engine
} // namespace AGS
