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
#include "game/dynobj/script_date_time.h"

#include <ctime>

#include "debug/debug_log.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/stream.h"

using namespace AGS::Common;

int ScriptDateTime::Dispose(void * /*address*/, bool /*force*/)
{
    // always dispose a DateTime
    delete this;
    return 1;
}

const char *ScriptDateTime::GetType()
{
    return "DateTime";
}

ScriptDateTime::ScriptDateTime(const ClockTimePoint &time)
{
    SetTime(time);
}

/* static */ ScriptDateTime *ScriptDateTime::FromStdTime(const time_t &time)
{
    ScriptDateTime *date_time = new ScriptDateTime();
    date_time->SetTime(SystemClock::from_time_t(time));
    return date_time;
}

/* static */ ScriptDateTime *ScriptDateTime::FromRawTime(int raw_time)
{
    ScriptDateTime *date_time = new ScriptDateTime();
    date_time->SetTime(ClockTimePoint(std::chrono::seconds(raw_time)));
    return date_time;
}

/* static */ ScriptDateTime *ScriptDateTime::FromFullDate(int year, int month, int day, int hour, int minute,
                                                          int second)
{
    // NOTE: we do not init our calendar fields here directly, and instead
    // go through SetTime, in case the combination of input values does not
    // represent a true date, in which case it may be auto corrected when
    // constructing a time point.
    std::tm tm = {
        /* .tm_sec  = */ second,
        /* .tm_min  = */ minute,
        /* .tm_hour = */ hour,
        /* .tm_mday = */ day,
        /* .tm_mon  = */ month - 1,
        /* .tm_year = */ year - 1900,
    };
    tm.tm_isdst = -1; // use DST value from local time zone
    ScriptDateTime *date_time = new ScriptDateTime();
    date_time->SetTime(std::chrono::system_clock::from_time_t(std::mktime(&tm)));
    return date_time;
}

void ScriptDateTime::SetTime(const ClockTimePoint &time)
{
    // NOTE: subject to year 2038 problem due to shoving seconds since epoch into an int32
    std::time_t time_sec = SystemClock::to_time_t(time);
    std::tm *local_time = std::localtime(&time_sec);
    const auto raw_time = std::chrono::duration_cast<std::chrono::seconds>(time.time_since_epoch()).count();
    if (local_time == nullptr || raw_time < 0 || raw_time > INT32_MAX)
    {
        debug_script_warn("DateTime: failed to initialize, bad input or date is in unsupported range");
        return;
    }

    _rawtime = static_cast<int32_t>(raw_time);
    _msSinceSecond = std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count() % 1000;
    _hour = local_time->tm_hour;
    _minute = local_time->tm_min;
    _second = local_time->tm_sec;
    _day = local_time->tm_mday;
    _month = local_time->tm_mon + 1;
    _year = local_time->tm_year + 1900;
}

size_t ScriptDateTime::CalcSerializeSize(const void * /*address*/)
{
    return sizeof(int32_t) * 7;
}

void ScriptDateTime::Serialize(const void * /*address*/, Stream *out)
{
    out->WriteInt32(_year);
    out->WriteInt32(_month);
    out->WriteInt32(_day);
    out->WriteInt32(_hour);
    out->WriteInt32(_minute);
    out->WriteInt32(_second);
    out->WriteInt32(_rawtime);
    // v3.6.3.3
    out->WriteInt32(_msSinceSecond);
}

void ScriptDateTime::Unserialize(int index, Stream *in, size_t /*data_sz*/)
{
    _year = in->ReadInt32();
    _month = in->ReadInt32();
    _day = in->ReadInt32();
    _hour = in->ReadInt32();
    _minute = in->ReadInt32();
    _second = in->ReadInt32();
    _rawtime = in->ReadInt32();
    // v3.6.3.3
    _msSinceSecond = in->ReadInt32();
    ccRegisterUnserializedObject(index, this, this);
}
