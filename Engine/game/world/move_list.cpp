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
#include "game/world/move_list.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "util/common.h"
#include "util/field_table.h"

using namespace AGS::Common;

namespace
{

// The run's parameters (RunPathParams), and a view animation's flow (ViewAnimateParams' base, object.cpp). Here, with
// the move list's table that holds them, so that the move list links without the game's objects (engine_test). The
// struct has constructors, so its fields cannot be counted (FieldsCoverStruct).
constexpr FieldRow<AnimFlowParams> kAnimFlowParamsFields[] = {
    Field<&AnimFlowParams::Flow>("Flow"),
    Field<&AnimFlowParams::InitialDirection>("InitialDirection"),
    Field<&AnimFlowParams::Direction>("Direction"),
};

// A move list is saved whole (the "Move Lists" block). The position is derived: a restore computes it from the saved
// fields (ComputeCurrentPos: StageStart, StageSteps, StageSpeeds[Stage] and the run's direction), and every step of the
// move sets it again
constexpr FieldRow<MoveList> kMoveListFields[] = {
    Field<&MoveList::Path>("Path"),
    Field<&MoveList::StageSpeeds>("StageSpeeds"),
    Field<&MoveList::StageFlags>("StageFlags"),
    Field<&MoveList::Stage>("Stage"),
    Field<&MoveList::StageStart>("StageStart"),
    Field<&MoveList::StageSteps>("StageSteps"),
    Field<&MoveList::Done>("Done"),
    Field<&MoveList::RunParams>("RunParams"),
    Field<&MoveList::CurrentPos>("CurrentPos", FieldRole::Derived),
};
static_assert(FieldsCoverStruct(kMoveListFields), "MoveList: a field has no row in kMoveListFields");

} // namespace

FieldTable<AnimFlowParams> AnimFlowParams::Fields()
{
    return {"AnimFlowParams", kAnimFlowParamsFields};
}

FieldTable<MoveList> MoveList::Fields()
{
    return {"MoveList", kMoveListFields};
}

float MoveList::GetStepLength() const
{
    assert(GetNumStages() > 0);
    const float permove_x = StageSpeeds[Stage].X;
    const float permove_y = StageSpeeds[Stage].Y;
    return std::sqrt(permove_x * permove_x + permove_y * permove_y);
}

float MoveList::GetPixelUnitFraction() const
{
    assert(GetNumStages() > 0);
    const float distance = GetStepLength() * StageSteps;
    return distance - std::floor(distance);
}

void MoveList::SetPixelUnitFraction(float frac)
{
    assert(GetNumStages() > 0);
    const float permove_dist = GetStepLength();
    StageSteps = permove_dist > 0.f ? (1.f / permove_dist) * frac : 0.f;
}

void MoveList::Complete()
{
    switch (RunParams.Flow)
    {
    case kAnimFlow_Once:
    case kAnimFlow_OnceAndBack: StageStart = RunParams.IsForward() ? Path[GetNumStages() - 1] : Path[0]; break;
    case kAnimFlow_OnceAndReset: StageStart = RunParams.IsForward() ? Path[0] : Path[GetNumStages() - 1]; break;
    }

    CurrentPos = StageStart;
    Done = 1;
}

void MoveList::ResetToBegin()
{
    // For backwards direction: set stage to the one before last,
    // because it's the stage which contains move speeds between these two
    ResetToStage(RunParams.IsForward() ? 0 : GetNumStages() - 2, 0.f);
}

void MoveList::ResetToEnd()
{
    const int to_stage = RunParams.IsForward() ? GetNumStages() - 2 : 0;
    // We need to calculate what is the part just prior to ending the stage
    ResetToStage(to_stage, 1.f);
}

void MoveList::ResetToStage(int stage, float progress)
{
    // NOTE: we clamp the stage by the one before last,
    // because it's the stage which contains move speeds between these two
    Stage = Math::Clamp<int>(stage, 0, GetNumStages() - 2);
    StageSteps = CalcPartsFromProgress(Stage, Math::Clamp(progress, 0.f, 1.f));
    StageStart = RunParams.IsForward() ? Path[Stage] : Path[Stage + 1];
    CurrentPos = CalcCurrentPos();
}

void MoveList::SetStageDoneSteps(float parts)
{
    StageSteps = Math::Clamp(parts, 0.f, CalcStagePartsNum(Stage));
    CurrentPos = CalcCurrentPos();
}

bool MoveList::Forward(bool do_step)
{
    // Safety fix, in case StageSteps became invalid
    if (std::isnan(StageSteps) || StageSteps < 0.f)
        StageSteps = 0.f;

    if (do_step)
    {
        StageSteps += 1.f;
        return OnProgressChanged(1.f);
    }
    else
    {
        // Reapply whole progress at once as a single step from 0
        return OnProgressChanged(StageSteps);
    }
}

bool MoveList::Backward(bool do_step)
{
    // Safety fix, in case StageSteps became invalid
    if (std::isnan(StageSteps) || StageSteps < 0.f)
        StageSteps = 0.f;

    if (do_step)
    {
        StageSteps -= 1.f;
        if (StageSteps < 0.f)
        {
            // TODO: perform smooth transition also in the case of RevertStage
            return RevertStage();
        }
        else
        {
            return OnProgressChanged(-1.f);
        }
    }
    else
    {
        // Reapply whole progress at once as a single step from 0
        return OnProgressChanged(StageSteps);
    }
}

bool MoveList::NextStage()
{
    RunParams.IsForward() ? Stage++ : Stage--;
    if (((Stage < 0) || (Stage >= GetNumStages() - 1)) && OnPathCompleted())
    {
        Complete();
        return false;
    }
    else
    {
        StageSteps = 0.f;
        Done = 0;
        StageStart = RunParams.IsForward() ? Path[Stage] : Path[Stage + 1];
        CurrentPos = StageStart;
        return true;
    }
}

bool MoveList::RevertStage()
{
    RunParams.IsForward() ? Stage-- : Stage++;
    if ((Stage < 0) || (Stage >= GetNumStages() - 1))
    {
        OnPathRevertedBack();
        return true;
    }
    else
    {
        StageSteps = CalcStagePartsNum(Stage);
        StageStart = RunParams.IsForward() ? Path[Stage] : Path[Stage + 1];
        // FIXME: use round to nearest here?
        CurrentPos = CalcCurrentPos();
        return true;
    }
}

float MoveList::GetStageProgress() const
{
    return StageSteps / CalcPartsFromProgress(Stage, 1.f);
}

Pointf MoveList::CalcCurrentPos() const
{
    const float move_dir_factor = RunParams.IsForward() ? 1.f : -1.f;
    const float x_per_move = StageSpeeds[Stage].X * move_dir_factor;
    const float y_per_move = StageSpeeds[Stage].Y * move_dir_factor;
    return Pointf(StageStart.X + (x_per_move * StageSteps), StageStart.Y + (y_per_move * StageSteps));
}

float MoveList::CalcStagePartsNum(uint32_t stage) const
{
    return CalcPartsFromProgress(stage, 1.f);
}

float MoveList::CalcPartsFromProgress(uint32_t stage, float progress) const
{
    // NOTE: the last stage has no movement, so no progress can be made
    if (stage < 0 || stage >= GetNumStages() - 1)
        return 0.f;

    // The stage lies between Path[stage] and Path[stage + 1] in either direction of the run
    const Point &stage_end = Path[stage + 1];

    progress = Math::Clamp(progress, 0.f, 1.f);
    const float x_parts = (StageSpeeds[stage].X != 0.f)
                              ? std::fabs(((stage_end.X - Path[stage].X) * progress) / StageSpeeds[stage].X)
                              : 0.f;
    const float y_parts = (StageSpeeds[stage].Y != 0.f)
                              ? std::fabs(((stage_end.Y - Path[stage].Y) * progress) / StageSpeeds[stage].Y)
                              : 0.f;
    return std::max(x_parts, y_parts);
}

bool MoveList::OnProgressChanged(float step)
{
    const int cur_stage = Stage;
    const int tar_pos_stage = RunParams.IsForward() ? (Stage + 1) : (Stage);
    const float move_dir_factor = RunParams.IsForward() ? 1.f : -1.f;
    const float x_per_move = StageSpeeds[cur_stage].X * move_dir_factor;
    const float y_per_move = StageSpeeds[cur_stage].Y * move_dir_factor;
    const Point target = Path[tar_pos_stage];

    // Calculate next positions
    const float max_x_pos = StageStart.X + (x_per_move * StageSteps);
    const float max_y_pos = StageStart.Y + (y_per_move * StageSteps);
    const float old_x_pos = StageStart.X + (x_per_move * (StageSteps - step)),
                old_y_pos = StageStart.Y + (y_per_move * (StageSteps - step));

    // FIXME: use round to nearest here?
    int x_pos = static_cast<int>(max_x_pos), y_pos = static_cast<int>(max_y_pos);
    // Check if finished either horizontal or vertical movement;
    // snap to the target (in case run over)
    if (((x_per_move > 0) && (x_pos >= target.X)) || ((x_per_move < 0) && (x_pos <= target.X)))
        x_pos = target.X;
    if (((y_per_move > 0) && (y_pos >= target.Y)) || ((y_per_move < 0) && (y_pos <= target.Y)))
        y_pos = target.Y;

    // TODO: x_pos and y_pos are assumed to reach the target with proper timing, in accordance to their speeds.
    // If something goes wrong on big distances with very sharp angles, snap at a remaining 1 px.

    // Handle end of move stage
    if (x_pos == target.X && y_pos == target.Y)
    {
        // this stage is done, go on to the next stage, or stop
        if (NextStage())
        {
            // Smooth out next stage transition by carrying over remaining % of the previous move
            const float frac_complete_x =
                (max_x_pos != old_x_pos) ? (x_pos - old_x_pos) / (max_x_pos - old_x_pos) : 1.f;
            const float frac_complete_y =
                (max_y_pos != old_y_pos) ? (y_pos - old_y_pos) / (max_y_pos - old_y_pos) : 1.f;
            const float lost_frac = std::max(1.f - frac_complete_x, 1.f - frac_complete_y);
            StageSteps += lost_frac;
            return true; // proceed to the next stage
        }
        else
        {
            return false; // end of path
        }
    }
    else
    {
        CurrentPos = Point(x_pos, y_pos);
        return true;
    }
}

bool MoveList::OnPathCompleted()
{
    switch (RunParams.Flow)
    {
    case kAnimFlow_OnceAndReset:
        // Reset to begin and stop
        ResetToBegin();
        return true;
    case kAnimFlow_OnceAndBack:
        // Test if we are already back, in which case stop
        if (RunParams.Direction != RunParams.InitialDirection)
            return true;
        // Change direction and continue
        RunParams.Direction = RunParams.IsForward() ? kAnimDirBackward : kAnimDirForward;
        ResetToBegin(); // reset to be sure that the position is correct
        return false;
    case kAnimFlow_Repeat:
        // Reset to begin and continue
        ResetToBegin();
        return false;
    case kAnimFlow_RepeatAlternate:
        // Change direction and continue
        RunParams.Direction = RunParams.IsForward() ? kAnimDirBackward : kAnimDirForward;
        ResetToBegin(); // reset to be sure that the position is correct
        return false;
    default:
        // just stop
        return true;
    }
}

void MoveList::OnPathRevertedBack()
{
    switch (RunParams.Flow)
    {
    case kAnimFlow_Once:
    case kAnimFlow_OnceAndReset: ResetToBegin(); break;
    case kAnimFlow_OnceAndBack:
        if (RunParams.Direction == RunParams.InitialDirection)
        {
            ResetToBegin();
        }
        else
        {
            ResetToBegin();
            RunParams.Direction = RunParams.IsForward() ? kAnimDirBackward : kAnimDirForward;
        }
        break;
    case kAnimFlow_Repeat: ResetToEnd(); break;
    case kAnimFlow_RepeatAlternate:
        ResetToBegin();
        RunParams.Direction = RunParams.IsForward() ? kAnimDirBackward : kAnimDirForward;
        break;
    }
}

void MoveList::ComputeCurrentPos()
{
    // Complete() leaves a finished list at the stage's start
    CurrentPos = (IsDone() || Stage >= StageSpeeds.size()) ? StageStart : Point(CalcCurrentPos());
}

namespace MoveListOp
{

// Negative move speeds become fractional, e.g. -2 = 1/2 speed.
inline float InputSpeedToVelocity(float speed_val)
{
    if (speed_val < 0.f)
    {
        return 1.f / (-speed_val);
    }
    else
    {
        return speed_val;
    }
}

// Calculates velocity vector length from x/y speed components
inline float CalcMoveSpeedAtAngle(float speed_x, float speed_y, float dist_x, float dist_y)
{
    float use_move_speed;
    // short circuit degenerate "simple" cases
    if (dist_x == 0.f || speed_x == 0.f)
    {
        use_move_speed = speed_y;
    }
    else if (dist_y == 0.f || speed_y == 0.f || speed_x == speed_y)
    {
        use_move_speed = speed_x;
    }
    else
    {
        // different X and Y move speeds
        // speed_x and speed_y are the axis of an ellipse, whose border represent the "valid"
        // movement speeds at each angle. The equation for that is
        // (x/a)^2 + (y/b)^2 = 1
        // where
        // a == speed_x
        // b == speed_y
        // ydist and xdist give a straight line for the movement at this stage. Its equation is
        // y = mx
        // The slope m is ydist/xdist.
        // The velocity we want to compute is the length of the segment of that line from the
        // origin to its intersection with the ellipse. The coordinates of that intersection
        // can be found by substituting y = mx into the equation of the ellipse to solve for
        // x, and then solving back for y. The velocity is then computed by the Pythagorean theorem.
        float a_squared = speed_x * speed_x;
        float b_squared = speed_y * speed_y;
        float m_squared = (dist_y * dist_y) / (dist_x * dist_x);
        float v_squared = (a_squared * b_squared * (1.f + m_squared)) / (b_squared + a_squared * m_squared);
        use_move_speed = sqrtf(v_squared);
    }
    // validate that the computed speed is in a valid range
    assert(use_move_speed >= std::min(speed_x, speed_y) && use_move_speed <= std::max(speed_x, speed_y));
    return use_move_speed;
}

// The movement of one step toward (dist_x, dist_y) at the velocities of InputSpeedToVelocity
static Pointf CalcStepToward(float move_speed_x, float move_speed_y, float dist_x, float dist_y)
{
    // Special case for vertical and horizontal movements
    if (dist_x == 0.f)
        return Pointf(0.f, (dist_y < 0.f) ? -move_speed_y : move_speed_y);
    if (dist_y == 0.f)
        return Pointf((dist_x < 0.f) ? -move_speed_x : move_speed_x, 0.f);

    const float abs_dist_x = std::abs(dist_x);
    const float abs_dist_y = std::abs(dist_y);
    float use_move_speed = CalcMoveSpeedAtAngle(move_speed_x, move_speed_y, abs_dist_x, abs_dist_y);
    float angle = atan(abs_dist_y / abs_dist_x);

    // now, since new opp=hyp*sin, work out the Y step size
    float new_y_move = use_move_speed * sin(angle);

    // since adj=hyp*cos, work out X step size
    float new_x_move = use_move_speed * cos(angle);

    // validate that the computed movement isn't larger than the set maxima
    assert(new_x_move <= move_speed_x && new_y_move <= move_speed_y);

    return Pointf((dist_x < 0.f) ? -new_x_move : new_x_move, (dist_y < 0.f) ? -new_y_move : new_y_move);
}

Pointf CalcMoveStep(float move_speed_x, float move_speed_y, float dir_x, float dir_y)
{
    return CalcStepToward(InputSpeedToVelocity(move_speed_x), InputSpeedToVelocity(move_speed_y), dir_x, dir_y);
}

// Calculates the X and Y per game loop, for this stage of the movelist
static void CalculateMoveStage(MoveList &mls, uint32_t index, float move_speed_x, float move_speed_y)
{
    assert(index < mls.Path.size() && index < mls.StageSpeeds.size() && index < mls.StageFlags.size());
    if (index >= mls.Path.size())
    {
        return;
    }

    // work out the x & y per move. First, opp/adj=tan, so work out the angle
    if (mls.Path[index] == mls.Path[index + 1])
    {
        mls.StageSpeeds[index].X = 0.f;
        mls.StageSpeeds[index].Y = 0.f;
        return;
    }

    const Point &start = mls.Path[index];
    const Point &dest = mls.Path[index + 1];
    mls.StageSpeeds[index] = CalcStepToward(move_speed_x, move_speed_y, static_cast<float>(dest.X - start.X),
                                            static_cast<float>(dest.Y - start.Y));
}

static bool CalculateMoveList(MoveList &mls, const std::vector<Point> &path, float move_speed_x, float move_speed_y,
                              const std::vector<Pointf> &move_speeds, uint8_t stage_flag,
                              const RunPathParams &run_params)
{
    MoveList mlist;
    mlist.Path = path;
    // Ensure there are at least 2 pos elements (required for the further algorithms)
    if (mlist.Path.size() == 1)
    {
        mlist.Path.push_back(mlist.Path[0]);
    }
    mlist.StageSpeeds.resize(path.size());
    mlist.StageFlags.resize(path.size(), stage_flag);

    if (move_speeds.empty())
    {
        const float fspeed_x = InputSpeedToVelocity(move_speed_x);
        const float fspeed_y = InputSpeedToVelocity(move_speed_y);
        for (uint32_t i = 0; i < mlist.GetNumStages() - 1; i++)
        {
            CalculateMoveStage(mlist, i, fspeed_x, fspeed_y);
        }
    }
    else
    {
        for (uint32_t i = 0; i < mlist.GetNumStages() - 1 && i < move_speeds.size(); i++)
        {
            const float fspeed_x = InputSpeedToVelocity(move_speeds[i].X);
            const float fspeed_y = InputSpeedToVelocity(move_speeds[i].Y);
            CalculateMoveStage(mlist, i, fspeed_x, fspeed_y);
        }
    }

    mlist.RunParams = run_params;
    mlist.ResetToBegin();
    mls = mlist;
    return true;
}

bool CalculateMoveList(MoveList &mls, const std::vector<Point> &path, float move_speed_x, float move_speed_y,
                       uint8_t stage_flag, const RunPathParams &run_params)
{
    assert(!path.empty());
    assert(move_speed_x != 0.f || move_speed_y != 0.f);
    if (path.empty() || (move_speed_x == 0.f) && (move_speed_y == 0.f))
    {
        return false;
    }

    return CalculateMoveList(mls, path, move_speed_x, move_speed_y, std::vector<Pointf>(), stage_flag, run_params);
}

bool CalculateMoveList(MoveList &mls, const std::vector<Point> &path, const std::vector<Pointf> &move_speeds,
                       uint8_t stage_flag, const RunPathParams &run_params)
{
    assert(!path.empty());
    assert(move_speeds.size() >= path.size() - 1);
    if (path.empty() || (move_speeds.size() < path.size() - 1))
    {
        return false;
    }

    return CalculateMoveList(mls, path, 0.f, 0.f, move_speeds, stage_flag, run_params);
}

bool AddWaypointDirect(MoveList &mls, int x, int y, float move_speed_x, float move_speed_y, uint8_t stage_flag)
{
    // Safety fixup, because the MoveList logic requires at least 2 points
    if (mls.GetNumStages() == 0)
    {
        mls.Path.emplace_back(x, y);
    }

    const float fspeed_x = InputSpeedToVelocity(move_speed_x);
    const float fspeed_y = InputSpeedToVelocity(move_speed_y);

    mls.Path.emplace_back(x, y);
    mls.StageSpeeds.resize(mls.Path.size());
    mls.StageFlags.resize(mls.Path.size(), stage_flag);
    mls.StageFlags[mls.GetNumStages() - 2] = stage_flag;
    // Calculate new stage starting from the one before last
    CalculateMoveStage(mls, mls.GetNumStages() - 2, fspeed_x, fspeed_y);
    return true;
}

void RecalculateMoveSpeeds(MoveList &mls, float old_speed_x, float old_speed_y, float new_speed_x, float new_speed_y)
{
    const float old_move_speed_x = InputSpeedToVelocity(old_speed_x);
    const float old_move_speed_y = InputSpeedToVelocity(old_speed_y);
    const float new_move_speed_x = InputSpeedToVelocity(new_speed_x);
    const float new_move_speed_y = InputSpeedToVelocity(new_speed_y);
    // save current stage's step lengths, for later StageSteps' update
    const Pointf old_stage_permove = mls.StageSpeeds[mls.Stage];

    for (uint32_t i = 0; (i < mls.GetNumStages()) && ((mls.StageSpeeds[i].X != 0.f) || (mls.StageSpeeds[i].Y != 0.f));
         ++i)
    {
        // First three cases where the speed is a plain factor, therefore
        // we may simply divide on old one and multiple on a new one
        if ((old_move_speed_x == old_move_speed_y) &&
                (new_move_speed_x == new_move_speed_y) // diagonal move at straight 45 degrees
            || (mls.StageSpeeds[i].X == 0)             // straight vertical move
            || (mls.StageSpeeds[i].Y == 0))            // straight horizontal move
        {
            mls.StageSpeeds[i].X = (mls.StageSpeeds[i].X * new_move_speed_x) / old_move_speed_x;
            mls.StageSpeeds[i].Y = (mls.StageSpeeds[i].Y * new_move_speed_y) / old_move_speed_y;
        }
        else
        {
            // Move at angle has adjusted speed factor, which we must recalculate first
            int start_x = mls.Path[i].X;
            int start_y = mls.Path[i].Y;
            int dest_x = mls.Path[i + 1].X;
            int dest_y = mls.Path[i + 1].Y;

            float dist_x = abs(start_x - dest_x);
            float dist_y = abs(start_y - dest_y);
            float old_speed_at_angle = CalcMoveSpeedAtAngle(old_move_speed_x, old_move_speed_y, dist_x, dist_y);
            float new_speed_at_angle = CalcMoveSpeedAtAngle(new_move_speed_x, new_move_speed_y, dist_x, dist_y);

            mls.StageSpeeds[i].X = (mls.StageSpeeds[i].X * new_speed_at_angle) / old_speed_at_angle;
            mls.StageSpeeds[i].Y = (mls.StageSpeeds[i].Y * new_speed_at_angle) / old_speed_at_angle;
        }
    }

    // now adjust current passed stage fraction
    if (mls.StageSteps >= 0.f)
    {
        const auto &new_stage_permove = mls.StageSpeeds[mls.Stage];
        if ((old_stage_permove.X != 0.f) && (new_stage_permove.X != 0.f))
        {
            mls.SetStageDoneSteps((mls.StageSteps * old_stage_permove.X) / mls.StageSpeeds[mls.Stage].X);
        }
        else if ((old_stage_permove.Y != 0.f) && (new_stage_permove.Y != 0.f))
        {
            mls.SetStageDoneSteps((mls.StageSteps * old_stage_permove.Y) / mls.StageSpeeds[mls.Stage].Y);
        }
        else
        {
            assert(false); // should never happen
        }
    }
}

} // namespace MoveListOp
