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
#pragma once

#include <cstdint>
#include <queue>
#include <vector>

#include "debug/assert.h"
#include "game/runtime_defines.h" // RunPathParams
#include "game/save/savegame.h"
#include "util/geometry.h"

// Forward declaration
namespace AGS
{
namespace Common
{
class Stream;
template <typename T>
struct FieldTable;
} // namespace Common
} // namespace AGS

#define LEGACY_MAXMOVESTAGES 256
enum MoveListStageFlags
{
    kMoveStage_Direct = 0x01 // ignoring walkable areas
};


// Before 4.0: 0 (3.5.0 pre-alpha); 1 (3.5.0) new pathfinder, arbitrary number of stages;
// 2 (3.6.1.9) skip empty lists, progress as float; 3060208 flags per stage
enum MoveListSvgVersion
{
    kMoveSvgVersion_400 = 4000000,   // fixed->floats, positions are int32
    kMoveSvgVersion_40006 = 4000006, // extra running params (repeat, dir)
    kMoveSvgVersion_40016 = 4000016, // sync with 3.6.2.8 (flags per stage)
    kMoveSvgVersion_40020 = 4000020, // expanded animation flow params
};

class MoveList
{
public:
    // TODO: protect all these fields!
    // - currently accessed directly only by the MoveListOp functions,
    //   must refactor movelist generation and similar utilities
    //
    // Waypoints, per stage
    std::vector<Point> Path;
    // StageSpeeds contain number of pixels done per a single step
    // along x and y axes; i.e. this is a movement vector, per path stage
    std::vector<Pointf> StageSpeeds;
    // Flags per stage (see MoveListStageFlags)
    std::vector<uint8_t> StageFlags;
    uint32_t Stage = 0; // current path stage
    Point StageStart;   // current stage's starting position
    // Steps made during current stage;
    // distance passed is calculated as StageSpeeds[Stage] * StageSteps;
    // made a fractional value to let recalculate movelist dynamically
    float StageSteps = 0.f;
    uint8_t Done = 0u;
    RunPathParams RunParams;
    Point CurrentPos; // current would-be position of a moving object

    // One row per field above (util/field_table.h); the class stays an aggregate (no private data, no constructor) so
    // that they can be counted
    static AGS::Common::FieldTable<MoveList> Fields();

    bool IsEmpty() const { return Path.empty(); }
    const RunPathParams &GetRunParams() const { return RunParams; }
    uint32_t GetNumStages() const { return static_cast<uint32_t>(Path.size()); }
    uint32_t GetStage() const { return Stage; }
    float GetStageDoneSteps() const { return StageSteps; }
    float GetStageProgress() const;
    const Point &GetFirstPos() const { return Path.front(); }
    const Point &GetLastPos() const { return Path.back(); }
    int GetCurrentStageFlags() const { return Stage < StageFlags.size() ? StageFlags[Stage] : 0; }
    bool IsStageDirect() const { return (GetCurrentStageFlags() & kMoveStage_Direct) != 0; }
    const std::vector<Point> &GetPath() const { return Path; }
    Point GetStagePos(uint32_t index) const
    {
        assert(index < Path.size());
        return index < Path.size() ? Path[index] : Point();
    }
    Pointf GetStageSpeed(uint32_t index) const
    {
        assert(index < StageSpeeds.size());
        return index < StageSpeeds.size() ? StageSpeeds[index] : Pointf();
    }
    const Point &GetCurrentPos() const { return CurrentPos; }
    const Pointf &GetCurrentSpeed() const { return StageSpeeds[Stage]; }

    // Gets a movelist's step length, in coordinate units
    // (normally the coord unit is a game pixel)
    float GetStepLength() const;
    // Gets a fraction of a coordinate unit that is in progress of stepping over;
    // (normally the coord unit is a game pixel)
    float GetPixelUnitFraction() const;
    // Sets a step progress to this fraction of a coordinate unit
    void SetPixelUnitFraction(float frac);

    bool IsDone() const { return Done != 0; }
    // Reset MoveList to the beginning, account for RunPathParams
    void ResetToBegin();
    // Reset MoveList to the path's end, account for RunPathParams
    void ResetToEnd();
    // Reset MoveList to the given stage and stage progress
    void ResetToStage(int stage, float progress);
    // Set MoveList's progress to the given number of steps within the current stage
    void SetStageDoneSteps(float parts);
    // Increment current stage's progress, update object position;
    // if the stage is complete, then progress to the next stage;
    // do_step tells whether to do a +1 step, or only update position using current progress.
    // returns if there's a new stage available
    bool Forward(bool do_step = true);
    // Decrement current stage's progress, update object position;
    // reverts to the previous stage if reached beyond progress 0.0;
    // returns if there's a new stage available
    // do_step tells whether to do a -1 step, or only update position using current progress.
    // TODO: support smooth walk transition?
    bool Backward(bool do_step = true);

    // Sets the derived position (CurrentPos) from the saved fields, as a list read from a save needs it: the stage's
    // start for a finished list and for a stage that the list has no speed for (a backward run that ended wraps Stage
    // below 0), otherwise the position of the stage's progress
    void ComputeCurrentPos();

    // Reads a list in the legacy save format (the "Move Lists" component)
    AGS::Engine::HSaveError ReadFromSavegame(AGS::Common::Stream *in, int32_t cmp_ver);

private:
    // Set MoveList to the done state; note this does not free the path itself
    void Complete();
    // Progress to the next stage, account for RunPathParams;
    // returns if there's a new stage available
    bool NextStage();
    // Reverts to the previous stage, account for RunPathParams;
    // returns if there's a new stage available
    bool RevertStage();
    // Calculates the would-be object position from current progress
    Pointf CalcCurrentPos() const;
    // Calculates the number of move steps in the stage (based on speeds)
    float CalcStagePartsNum(uint32_t stage) const;
    // Calculates the number of move steps corresponding to the given stage progress
    float CalcPartsFromProgress(uint32_t stage, float progress) const;
    // Handle stage progress change, possibly moves to the next stage;
    // returns if there's a new stage available
    bool OnProgressChanged(float step);
    // Handle end of path, either stop or reset to beginning, as per RunPathParams;
    // returns whether to stop movement ('true') or continue ('false')
    bool OnPathCompleted();
    // Handle reverting past the beginning of path, accounting to RunPathParams
    void OnPathRevertedBack();
};

// The move lists of a game's moving characters and room objects (Game::MoveLists; game/game.cpp add_movelist...)
struct MoveListState
{
    // The move lists by index; NOTE: slot MoveState::kNoMoveList is never used, as it means "no movelist" (the first
    // usable slot is the next). A removed list stays as an empty one.
    std::vector<MoveList> Lists;
    // The indexes of the empty lists, which add_movelist takes again, oldest first
    std::queue<uint32_t> FreeIDs;
};

// TODO: make these MoveList's public methods!
namespace MoveListOp
{
// Calculate the MoveList from the given navigation path and move speeds.
bool CalculateMoveList(MoveList &mls, const std::vector<Point> &path, float move_speed_x, float move_speed_y,
                       uint8_t stage_flag, const RunPathParams &run_params);
// Calculate the MoveList from the given navigation path and variable move speeds per section.
bool CalculateMoveList(MoveList &mls, const std::vector<Point> &path, const std::vector<Pointf> &move_speeds,
                       uint8_t stage_flag, const RunPathParams &run_params);
// Append a waypoint to the move list, skip pathfinding
bool AddWaypointDirect(MoveList &mls, int x, int y, float move_speed_x, float move_speed_y, uint8_t stage_flag);
// Recalculates MoveList's step speeds
void RecalculateMoveSpeeds(MoveList &mls, float old_speed_x, float old_speed_y, float new_speed_x, float new_speed_y);
} // namespace MoveListOp
