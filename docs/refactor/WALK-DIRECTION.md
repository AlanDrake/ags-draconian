# Design note: directional walking and a per-character pathfinder

Status: **PLAN.md F.4**, the progress there. Written 2026-11-26 against `ags4draconianr21` (4.00.00.34) as a
proposal; the user's decisions of 2026-12-04 are written in where the note left them open: both members at the
script API level `v400_34`, the command expires, `MoveDirection` later. "Not verified" at the end lists what was
reasoned from the source and not tested.

## Summary

Two additions to the script API, both additive (contract C3 is not touched):

| # | API | What it is for | Size (rough guess) |
|---|---|---|---|
| 1 | `Character.PathFinder` (readonly) | a `Pathfinder` that sees the room as that character's own walks do | tens of lines |
| 2 | `Character.WalkDirection(float dx, float dy)` | walk in a direction with collision and sliding, for gamepad and keyboard control | 150-250 lines plus tests |

1 is independent and small; it can go first. 2 replaces about 350 lines of game script that emulate it badly.

## Why

A game controlled with a gamepad stick needs "walk this way until I say otherwise, stop at walls, slide along
them". The API has only go-to-a-point commands (`Walk`, `WalkStraight`, `WalkPath`), so a script must aim at a
far point, re-aim when the stick turns, and choose a slide direction itself when the way is blocked. One game
did this in script. It took several rounds of play testing, and each defect came from an engine fact the
script cannot see:

| Seen in play | Cause in the engine | Script workaround |
|---|---|---|
| Player steps away from where it stands before every walk; pushing "down" is refused | `Room.PathFinder` cuts **every** solid character out of the mask, the asking one included: `RoomPathfinder::SyncPathfinder` calls `prepare_walkable_areas(-1)` (`script_pathfinder.cpp`), while a character's own moves use `prepare_walkable_areas(ch->ID)` (`move_character_impl`, `move_character_straight`). A solid character always stands in a hole of the script's mask | set `player.Solid = false` around every pathfinder call |
| Detours around edges | `Walk` plans its own JPS route to the traced point | `WalkStraight` only |
| Zigzag along a floor edge, then 3 px stop-and-go walks | no slide primitive: the script picks among rotated far-point traces, and each choice needs a threshold | axis slides, 30/60 degree slides, a sticky side, two thresholds, a re-check every 10 frames |
| Character glides when switching to a run view mid-walk (`MovementLinkedToAnimation` on) | not confirmed (see "Not verified") | stop, switch view and speed, walk again |

The result works but is fragile: 12 state variables, 16 quantized directions instead of the analog angle, and
slide rules that were checked only against an offline replay.

## 1. `Character.PathFinder`

```ags
/// Gets a Pathfinder that sees the room's walkable areas as this character does when it walks:
/// other solid characters and solid objects are obstacles, its own blocking area is not.
import readonly attribute Pathfinder* PathFinder;   // in Character
```

- `RoomPathfinder` gets a source character id (default -1, today's behaviour) that `SyncPathfinder` passes to
  `prepare_walkable_areas`. `Character_GetPathFinder` creates one with `ch->ID`; `Room.PathFinder` is unchanged.
- The rule "a blocking rectangle the character already stands in is ignored" then applies too, as it does for
  the character's walks.
- **Save:** `RoomPathfinder::Serialize` writes nothing today (`CalcSerializeSize` is 0). The id has to be
  written, so this is a layout change of a managed object's block: a branch on the revision in
  `Unserialize` and `kSaveRev_Current` + 1 (AGENTS.md "The save format").
  *Found on 2026-12-04:* neither pathfinder can be restored today, here or upstream: `AGSDeSerializer` has no
  branch for "RoomPathfinder" or "MaskPathfinder", so a save whose script holds one is refused with "unknown
  object type". There is no older layout to read, so no branch on the revision: both types are read as one
  `int32` (the mask sprite, as revision 5 already wrote it; the source character, new in revision 6), and an
  entry of another size is refused: a revision 5 save that holds a `RoomPathfinder` stays refused.
- **Manual:** `Room.PathFinder`'s page should say that every solid character and object is an obstacle. That
  is true today and not written anywhere.
- **Tests:** in a started test game with a room mask and two solid characters: `Trace` from a character's own
  position with `Character.PathFinder` leaves the position, with `Room.PathFinder` it does not; the other
  character's rectangle blocks both.

## 2. `Character.WalkDirection`

```ags
/// Walks the character in the given direction (room axes, y down) with its walking animation, for the
/// current game tick and the next: call it at every tick while the direction is held. Walkable areas apply
/// and the character slides along their edges. The length of (dx, dy) does not matter; (0, 0) stops.
import void WalkDirection(float dx, float dy);       // in Character
```

A `MoveDirection` twin without the animation (as `MoveStraight` is to `WalkStraight`) costs one flag and can
come with it or later.

### Semantics

| Point | Rule | Why |
|---|---|---|
| Lifetime | The command **expires**: when two character updates pass without a new call, the character stops | A held direction is input, not a command. `repeatedly_execute` does not run during a blocking action, so a persistent command could not be stopped by the script that gave it and the character would walk on through a cutscene. Expiry also means no saved state (below). Chosen by the user over a persistent command ("Alternatives") |
| Blocking | Non-blocking only | there is no destination to wait for |
| Mask | `prepare_walkable_areas(ch->ID)`: what `Walk` uses | no second definition of "walkable for this character" |
| Speed | `CalcMoveSpeedAtAngle(WalkSpeedX, WalkSpeedY, ...)` for the direction, read at every step; steps per update from `wantMoveNow`; `MovementLinkedToAnimation` as for any walk | the stepping stays inside `UpdateCharacterMoving`, so timing and animation are the existing code. `SetWalkSpeed` during the walk needs no recalculation |
| Slide | Per pixel, below. Never against either component of the direction; pushing straight into a wall stops | |
| Blocked | The character stays in the steered state (`Moving` is true) and shows its standing frame | walking in place looks wrong; the script keeps calling and the walk resumes when the way opens |
| Facing | Loop from `GetDirectionalLoop(ch, dx, dy)`: the **asked** direction, not the slid one. No turning steps (`OPT_CHARTURNWHENWALK` is ignored). A small hysteresis at loop boundaries so that a stick held near one does not flicker between two loops | the player faces where they push |
| Off the mask | No move, a `debug_script_log` line, as `move_character_straight` does today | consistent; the game can call `PlaceOnWalkableArea` |
| Other commands | `Walk`, `WalkStraight`, `WalkPath`, `Move*` replace a steered walk and keep the animation frame and wait timers, as `move_character_impl` already does between two walks. `WalkDirection` replaces a running walk the same way. `StopMoving` ends it | a game goes from stick control to a scripted approach walk without a hitch |
| `DestinationX/Y` | the current position | there is no destination; the manual already says "or current position if not moving" |
| `MotionPath` | null while steered | the list behind it is internal (next section) |
| Regions, room edges, "stands on hotspot" | unchanged: they read the position | |

### The slide rule

Every movement step is walked one pixel at a time along the step vector (a step is up to `WalkSpeedX` pixels,
so a single end-point test could jump a thin wall). For each pixel of the dominant axis, in this order:

1. the pixel the direction asks for, straight or diagonal. A diagonal needs one of its two orthogonal
   neighbours free (the rule of `RouteFinder.NoDiagonalStepBetweenWallCorners`);
2. else the dominant-axis pixel alone, else the minor-axis pixel alone;
3. else a **nudge**: the dominant-axis pixel shifted sideways by 1 to K pixels, toward the side of the
   direction's minor component. For an axis-aligned direction (a d-pad): the side already in use, else the
   only free side; both free is the tip of an obstacle, and the character stops;
4. else the step ends: blocked.

Nothing in 1-3 moves against either component of the direction, so reversal, zigzag and ping-pong are
excluded by construction, with no thresholds, no look-ahead and one byte of state (the nudge side). K is an
internal constant; start with 2.

**Measured** by a replay of this rule on the 53 room masks of a private game (start points every 6 px, 16
directions, 106,432 runs per setting; the replay is not in this repository):

| Rule | Mean progress along the direction | 8 d-pad directions only | Runs that moved against the direction |
|---|---|---|---|
| per pixel, K = 0 | 114.5 px | 106.6 px | 0 |
| per pixel, K = 1 | 116.1 px | 108.6 px | 0 |
| per pixel, K = 2 | 116.7 px | 109.4 px | 0 |
| per pixel, K = 3 | 117.0 px | 109.9 px | 0 |
| the tuned script heuristic | 118.2 px | 109.6 px | 0 (after its last round of fixes) |

Four situations taken from the play tests come out right with K = 0: the zigzag along a floor edge, the
stop-and-go along an edge, the end of an edge at a corner, and a corner where the character must stop. The
heuristic's small lead is its 60 degree slides along steep walls; whether steering should climb those at all
is a matter of feel, tuned through K.

### Implementation sketch

- **Stepping as a pure function**, new `Engine/game/navigation/steering.{h,cpp}` (game ring):
  `bool SteerStep(mask, resolution, Point &pos, Pointf &frac, int8_t &nudge_side, Pointf dir, float speed_x,
  float speed_y)`: advances `pos` by one movement step and says whether it moved. `frac` carries the
  sub-pixel remainder between steps. No `Game`, no `Room`: testable like `route_finder_test.cpp`.
  `CalcMoveSpeedAtAngle` is file-local in `move_list.cpp` today and has to be declared in `move_list.h`
  (reuse, not a copy).
- **The steered state is a live one-stage `MoveList`** with a new stage flag `kMoveStage_Steered = 0x02`:
  path `{start, current position}`, `StageSpeeds[0]` the last step vector. `IsMoving()`, `StopMoving`, the
  replacement by another walk, `is_moving_walkanim()` and the animation half of `UpdateCharacterMoving` then
  work without a change. `doNextCharMoveStep` branches on the flag: it builds the mask once per update, calls
  `SteerStep` in place of `do_movelist_move`, and skips the "bumped into another character, wait" logic (other
  solid characters are walls in the mask already).
- **Expiry** in `UpdateCharacterMoving` before the step: a tick counter that `Character_WalkDirection` sets
  to 2 and each update decrements; at 0, `Character_StopMoving`.
- **State:** `CharacterState` gets the direction, the tick counter, the fraction and the nudge side, each with
  a `Transient` row in `kCharacterStateFields`: a restored game has no steering input, and the first update
  after a restore ends a steered list that the save still holds. **No saved field, so no save revision for
  this part.** The new stage flag is a bit no older save sets.
- `Character_SetSpeed` skips `RecalculateMoveSpeeds` for a steered list. `Character_StopMovingEx` clears the
  steering state.
- **Script API:** `Character_WalkDirection` in `character.cpp`, one row in
  `Engine/game/script_api/character_api.cpp` (`"Character::WalkDirection^2"`), the declaration in
  `Editor/AGS.Editor/Resources/agsdefns.sh`.
- **Build lists** for the two new sources and the test: `Engine/CMakeLists.txt`, the `Solutions/` `.vcxproj`
  and `.filters`, `OSX/xcode/AGSKit`.

**Cost.** One `prepare_walkable_areas` per steered character per update that steps: a copy of the mask, what
one `Walk` call costs today, but at every tick (64 KB for a 320x200 room; 2 MB for a 1920x1080 one). Existing
paths are not touched, so the "no silent performance loss" rule is met; whether the copy matters in a large
room is to be measured. If it does: read `room.WalkAreaMask` directly and test the blocking rectangles one by
one, with the rectangle enumeration of `prepare_walkable_areas` moved into a helper that both use (not a
second copy of its rules).

### Tests

| Level | Cases |
|---|---|
| `steering_test.cpp`, on hand-made masks | open floor: a straight line at the right speed for the angle; wall ahead: stops, and at the last walkable pixel; diagonal direction along a horizontal edge: x advances, y stays (the zigzag case); into a corner: stops; a 1 px step with K >= 1: climbs it; diagonal gap between wall corners: not squeezed through; axis-aligned direction at a tip: stops; thin wall and a 7 px step: not jumped. Property, on random masks: no pixel of any run is against either component of the direction |
| Character, in a started test game | expires two updates after the last call; `Walk` replaces a steered walk and `Frame` is kept; `WalkDirection` replaces a walk; `StopMoving`; `SetWalkSpeed` mid-walk changes the next step; `ChangeView` mid-walk: frames advance and the position changes on the following updates; off the mask: no move |
| `restore_flow` | a save taken during a steered walk restores to a standing character that is not moving |
| Auto-test game | `test-walkdirection.asc` (needs the test game's release with the new API, `docs/context/workflows.md`) |

### What the game script becomes

```ags
function repeatedly_execute()
{
  // the game's own choices stay in script: dead zone, depth projection, who owns the stick
  if (stick_magnitude > dead_zone) player.WalkDirection(stick_x * 3.0, stick_y);
}
```

Walk/run switching, "the stick cancels an approach walk" and device handling stay in script. The far-point
tracing, the slide rules and their state go away.

## Documentation duties

Manual pages `Character.md` and `Pathfinder.md` (plus the note on `Room.PathFinder`), `Changes.txt` under
"Script API", the generated agent API pages. Both members are declared under `SCRIPT_API_v400_34` in
`agsdefns.sh`, beside `Joystick.Rumble` (the user, 2026-12-04: no new level).

## Alternatives considered

| Alternative | Why not |
|---|---|
| Stay in script | the table in "Why": every defect was an engine fact the script cannot see, and the next game repeats them |
| Engine re-plans a far-point `MoveList` (trace, pick a slide, re-issue when blocked or turned) | the script's algorithm moved into C++: the right mask for free, but still thresholds, a re-check interval and straight segments along curved edges |
| Steered state without a `MoveList` (widen `IsMoving()`) | `MoveState::IsMoving()` is `MoveListID > kNoMoveList`, shared with room objects and tested all over the character code; a live list reuses every one of those paths |
| A persistent command, like `Walk` | needs saved state (a save revision) and an answer to "who stops it during a blocking action". Workable: stop it when `InBlockingAction` turns true; a non-blocking cutscene stays the script's duty. Expiry needs neither |
| Stick magnitude as speed | with `MovementLinkedToAnimation` the feet slide; a walk/run switch through `SetWalkSpeed` and `ChangeView` covers the need. Can be added later as an optional parameter |

## As built (2026-12-04)

Where the code differs from the note above, and what building it settled:

- **Expiry after one update, not two.** `repeatedly_execute_always` runs before the character update of a
  tick and `repeatedly_execute` after it (`UpdateGameOnce`), so a call covers the next update either way:
  `SteerAsked` is set by the call and consumed by the update, and an update that finds it unset ends the walk.
- **From standing it starts as a walk does** (`move_character_impl`): one update's wait, in which the first
  walking frame shows; with `MovementLinkedToAnimation` the first step comes after that frame's time. One that
  replaces a walk keeps that walk's timers and frame. A first build started without the wait; tried in a game
  (the user, 2026-12-04: walk speed 4 by 1, linked to the animation), a light tap of the stick made a whole step at
  once.
- **Rule 2 of the slide rule only for a diagonal pixel.** A straight pixel that the mask stops goes to the nudge,
  then is lost; taking "the minor-axis pixel alone" there would slide along a wall at full speed whatever the
  angle. The remainder is cleared per axis whose move was lost, so a direction nearly straight into a wall slides
  at the rate of its other component; a step that moves no pixel but keeps such a remainder is `Waiting`, not
  `Blocked`, and the walking animation goes on.
- **`(0, 0)` and a non-finite component end a walk in a direction only**, not a `Walk` that a click started: a
  script may pass the stick every update.
- **The loop margin** is 10 degrees either way (`FaceSteerDirection`).
- **Turning, against the Facing row above:** a change of loop turns step by step as a walk turns to a new stage
  (`face_walk_loop`, taken out of `fix_player_sprite`), when the game and the character turn before walking; the
  character does not move while it turns, a new direction waits for the turn's end, and a release during a turn
  lets it finish. The user, 2026-12-04, after a run in a game with "Turn before walking" on: the stick's walk
  snapped where a click's turned. Chosen over turning only from standing to try first; no test has the option on.
- **The slide rule is `SteerStep`** (`Engine/game/navigation/steering.h`), the stepping of a move list's stage
  in a direction is `MoveListOp::CalcMoveStep`, which `CalculateMoveStage` now calls too (one copy of the
  speed-at-angle code).
- **A `Transient` row does not change** `Engine/test/data/save_schema.txt`; the pinned start of a game
  (`GameEntities.StartedGameIsAsPinned`) lists the five new members.
- **A view change mid-walk** (`Character_ChangeView`) keeps a walk in a direction going, its frames advancing
  1, 2, 3, 1 and the position with them (`LoadedRoomWithCharacters.WalkDirectionTakesSpeedAndViewChanges`):
  the glide was not reproduced in the engine; `MovementLinkedToAnimation` was not part of that test.
- **`prepare_walkable_areas`** copies `WalkAreaMask`, which `RemoveWalkableArea` changes: a disabled area is
  unwalkable to steering as to `Walk`.

## Not verified

- The line counts were guesses; the live-list idea held (step 2's tests run it through `UpdateCharacterMoving`).
- A save taken during a walk in a direction is not restored by a test: the restore gives `SteerAsked` a new
  game's value (`Transient`), so the first update ends the walk, as the expiry test shows for the running game.
- `MovementLinkedToAnimation` during a walk in a direction, and the cost of one `prepare_walkable_areas` per
  step in a large room, were not measured.
- The replay approximates: no solid characters or objects, no walk speeds or timing, its own line walker.
  Its numbers compare slide rules on mask geometry and nothing else.
- Upstream's interest in either API was not checked.
