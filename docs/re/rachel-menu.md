# Rachel's Retreat: the main menu's native side (`OnPlay`, the loader, the screen FSM)

Source: static analysis of `work/extract/Rachel's Retreat/Rachels_Retreat.exe` (PE32, image base 0x400000, VA = file offset +
0x400000 for `.rdata`) in Ghidra 12.2 headless (`brew install ghidra`; the cask no longer exists). The game was never run.
Function names are Ghidra's `FUN_<va>`, and the names in brackets are ours. Items marked **(inference)** are not directly visible
in the code. Everything else is read from the decompiler or the disassembly. Scene facts come from the extracted
`work/pfp/scenes/...` files.

Reproduce: `port/probe/ghidra/DumpRefs.java` (xrefs, decompile, disassemble, instruction scan) and `port/probe/ghidra/run.sh`
(re-runs it on the saved project `port/probe/out/ghidra/rachel.gpr`). The raw outputs quoted below are
`port/probe/out/ghidra/run{1..18}.txt`.

## 1. Answer

`OnPlay` sends event **2** to the game controller's screen state machine. The only transition on event 2 is
**main menu (1) → 9**. Its handler stops the music and reads two per-user int prefs of the current user (`curuser`):

- `<loc>_is_played`, where `<loc>` is the controller's current-location string. That string is **empty on a normal boot**, so
  the key is literally `_is_played`.
- `endornot`, which is 0 for a new user and set to 2 by the game-completion path.

Then:

| Player | Condition | Event | FSM | Screen swapped in |
|---|---|---|---|---|
| **New** (first Play for this user) | `_is_played == 0` and `endornot != 2` | sets `_is_played = 1` (saved), then **8** | 9 → **5** | `CanlComicsScreen` with **`scenes/comics/scene_01/comics.sxm`** (the intro comic) |
| **Returning** | `_is_played != 0` or `endornot == 2` | **5** | 9 → **6** | `CanlMapScreen` (`scenes/map_screen/map_screen.sxm`, created when the menu's textures finished loading) |

State 9 never shows a screen: the handler posts the follow-up event synchronously, so one click goes 1 → 9 → 5 or 1 → 9 → 6.
The intro comic ends (its `the_end` state, or its skip button) with `OnSkipComics()`. For the intro comic that posts event
`0xd` (5 → 6), so a new player reaches the same map screen right after the comic. **No pre-level dialog** is involved:
`InitPreLevelWindow`/`CanlLevelScreen` belong to starting a level from the map (event `0xb`).

The loader: the scene's `loading` state calls `OnTexturesLoadingStart()`. That asks the asset loader to load the `common`
section of `scenes/load.xml` asynchronously, with a per-file progress callback and a done callback. The **done callback sets
`loading1` to `stoped`**, then makes the controller create the map screen and the loading screen and load
`configs/config.xml`. The scene's own `stoped → normal` chain enables the six buttons. **Nothing in the EXE sets
`unloading`**: the string does not occur in the binary and no script or scene sets it. `GAP-M2.md` §1 item 6 is wrong on that
point; the state is dead data.

## 2. The callbacks

### 2.1 The main-menu screen binds its callbacks (`FUN_004c2d10`, `CanlMainMenuScreen` callback binder)

Each callback is an 8-byte `{this, method}` closure pushed with `FUN_0051fe40(L, thunk 0x4c4170, 1)` and registered under its
name with `FUN_00520190(FUN_00527560(LUA_GLOBALSINDEX=-10002, name))` (`0xffffd8ee` = -10002). The thunk `0x4c4170` reads
upvalue 1 (`-10003`) and calls the method (run1).

| Lua name | String VA (file) | Method |
|---|---|---|
| `OnPlay` | 0x781208 (0x381208) | `0x4c31e0` |
| `OnOptionsButtonDown` | 0x781210 | `0x4c3200` |
| `OnExitButtonDown` | 0x781224 | `0x4c32b0` |
| `OnTrophiesButtonDown` | 0x781238 | `0x4c3320` (posts FSM event `0xf`, main menu → trophy room) |
| `OnHowToPlay` | 0x781250 | `0x4c3340` (DoLuaString of 0x7812c0: queues `DoModal('scripts/help_dialog.lua')`) |
| `OnChosePlayer` | 0x78125c | `0x4c33b0` |
| `OnTexturesLoadingStart` | 0x78126c (0x38126c) | `0x4c3460` |
| `MMPlayerChoices` | 0x781284 | `0x4c2fa0` (sets `username` `TTextObject` text to the current user's name) |

`OnCheckPlayer` is **not** a menu-screen callback. The game controller binds it in `FUN_004757b0`, together with
`OnSkipComics`, `ReturnToMainMenu`, `ReturnToMap`, `OnStartLevel` and the rest (string 0x77e150, file 0x37e150, xref
0x475e4d, method `0x476730`). The method injects the Lua already quoted in `GAP-M2.md` §4 row 8 (run3).

### 2.2 `OnPlay` (`0x4c31e0`)

```
004c31e0  PUSH ESI
004c31e1  PUSH 0x2
004c31e3  CALL 0x00408b40      ; controller singleton (&DAT_007fb658), constructed on first use by FUN_00475220
004c31e8  MOV ESI,EAX
004c31ea  CALL 0x00476600      ; controller->PostEvent(2)   (this in ESI, event on the stack)
004c31ef  POP ESI
004c31f0  RET
```

`OnPlay` takes no Lua arguments and does nothing else. The button's `down` state carries `snd_n="button_click"`.

## 3. The game controller's screen state machine

The singleton at `0x7fb658` (`FUN_00408b40` returns it; `FUN_00475220` constructs it, `FUN_004757b0` initialises it) owns
every screen:

| Offset | Content | Created by |
|---|---|---|
| `+0x9e4` | current FSM state | 0 in the constructor, 1 in `FUN_00476410`, transitions in `FUN_00476600` |
| `+0x9d8..0x9dc` | transition table (vector of 16-byte entries) | `FUN_004757b0` via `FUN_0047dbb0` |
| `+0x9f4` | **active screen** | every swap |
| `+0x9f0` | `CanlMainMenuScreen` (`scenes/main_menu_screen/main_menu_screen.sxm`) | `FUN_00476410` |
| `+0x9ec` | `CanlMapScreen` (`scenes/map_screen/map_screen.sxm`) | `FUN_0047d8f0` (loader done) |
| `+0x9fc` | `CanlLoadingScreen` (`scenes/loading/loading.sxm`) | `FUN_0047d8f0` (loader done) |
| `+0x9f8` | `CanlComicsScreen` | `FUN_00477670` (intro comic, `scene_01`) or `FUN_004778f0` (`scene_08`) |
| `+0xa00` | trophy room (`scenes/trophy_room/trophy_room.sxm`) | `FUN_00477a60` |
| `+0xa04` | `CFinalScreen` (`scenes/final_screen/final_screen.sxm`) | `FUN_00477b60` |
| `+0xa08` | `CanlLevelScreen` | `FUN_00476800` (start level) |
| `+0x1010`, `+0x1014` | current location string (`location0N`) and level string (`level0N`), ref-counted string handles | zeroed in the constructor (globals `0x7fc668`, `0x7fc66c`) and assigned when a level is chosen or started |

Screens are created by class name through a factory registry (`FUN_004d1030(name)` → `factory->create()`), loaded with
`screen->vtbl[0x50](path)`, and swapped with one idiom: `if (active) active->vtbl[0x38](); active = s; s->vtbl[0x34]();`
(deactivate the old screen, activate the new one).

### 3.1 Dispatch (`FUN_00476600`, PostEvent)

```c
for (each entry e in table)                     // entry = {from, to, event, handler}
    if (e.from == this->state && e.event == event) {
        this->state = e.to;
        e.handler(e.from, e.to);                // this in ECX/ESI
        return;
    }
// no match: the event is silently ignored
```

An event that is not valid in the current state is dropped, so a second click on Play (state 9, 5 or 6) does nothing.

### 3.2 Boot into the menu (`FUN_00478050`, controller update)

In state 0 the update accumulates frame time and, once it reaches 200 ms, calls `FUN_00476410`. That function does the
following:

1. It creates `CanlMainMenuScreen` and loads `scenes/main_menu_screen/main_menu_screen.sxm`.
2. It reads `logo/logo.xml` into up to 10 `button_logo_%d` `TButtonLogo`s.
3. It allocates the 0x224-byte object at `+0x100c` (`FUN_00474ea0`).
4. It sets **state = 1** and swaps the menu in.

From then on the update ticks the asset loader (`DAT_007fa384->vtbl[0x24]`) and the active screen (`vtbl[0x28]`), or the
loading screen while `+0x104c != 0`.

### 3.3 The transition table (`FUN_004757b0`, disassembly 0x4757cf–0x475c78, run5)

State and event names are **(inference)** from what the handlers swap to.

| from | to | event | handler | Handler effect |
|---|---|---|---|---|
| 1 menu | 9 | **2 Play** | `0x477770` | the new/returning decision above; posts 8 or 5 |
| 9 | 5 intro comic | 8 | `0x477670` | `CanlComicsScreen` + `scenes/comics/scene_01/comics.sxm`, swap |
| 9 | 6 map | 5 | `0x476690` | load the user's game state (`FUN_0045a9e0`, `CanlPrefsStream`), refresh the map (`FUN_004ca4a0`, `FUN_004ccc20(-1)`), swap to `+0x9ec` |
| 5 | 6 | `0xd` comic done | `0x476690` | as above |
| 8 | 6 | `0xd` | `0x476690` | as above |
| 6 / 3 | 7 level | `0xb` start level | `0x476800` | sets location/level, swaps to the loading screen, creates `CanlLevelScreen`, `+0x104c = 2` |
| 6 / 3 / 7 / `0xe` | 1 menu | `0xa` | `0x4766f0` | swap to `+0x9f0` (the same menu object; `loading1` stays `normal`) |
| 7 | 6 | 4 | `0x4767a0` | back to the map |
| `0xe` | 6 | 4 | `0x4767a0` | back to the map |
| 7 | 3 | 6 | `0x4767a0` | back to the map |
| 7 | 3 | 7 | `0x47c4a0` | back to the map after a level (location bookkeeping) |
| 3 | 3 | 7 | `0x47c5d0` | same as `0x47c4a0` |
| 6 | 3 | 7 | `0x47c5d0` | same as `0x47c4a0` |
| 7 | 3 | `0x14` | `0x478af0` | unlock the next location, back to the map |
| 7 / `0xa` | 8 ending comic | `0xc` | `0x4778f0` | `scenes/comics/scene_08/comics_scene_08.sxm`, stop music and sfx |
| 7 / 1 / 6 / 3 | `0xa` / `0xb` / `0xc` / `0xd` trophy room | `0xe` / `0xf` / `0x10` / `0x10` | `0x477a60` | trophy room |
| `0xa`..`0xd` | 7 / 1 / 6 / 3 | `0x11` close trophies | `0x477af0` | swap back to the screen of the target state |
| 7 / `0xa` / 8 | `0xe` final | `0x12` | `0x477b60` | `CFinalScreen` |

### 3.4 The Play handler (`FUN_00477770`, disassembly run7)

```
SoundEvent("stop_music")                                     ; 0x779e68, FUN_00412da0/FUN_00412f30
cu      = prefs->GetInt("curuser", -1, -1)                   ; 0x7798a4; prefs = *DAT_007fa35c
played  = prefs->GetInt(this->loc + "_is_played", 0, cu) != 0 ; 0x77e4b8, FUN_0052b1d0 = string concat, this->loc = +0x1010
endflag = prefs->GetInt("endornot", 0, cu)                   ; 0x779afc
if (endflag == 2 || played)  PostEvent(5)                    ; 0x4778c2  -> map
else { prefs->SetInt(this->loc + "_is_played", 1, cu, 1);    ; FUN_00557570
       PostEvent(8) }                                        ; 0x4778be  -> intro comic
```

The argument order of `GetInt(key, default, user)` and `SetInt(key, value, user, flag)` is read from the push order.
`user = -1` is the global (non-user) scope **(inference)**.

About `this->loc` (`+0x1010`): the constructor zeroes it (`_DAT_007fc668 = 0`, `FUN_00475220`), and `FUN_0052a650` returns
`""` for a null handle. Every writer runs after leaving the menu: level start `FUN_00476800`, the `OnBeginLevelFrom*` handlers
`FUN_00476f50`/`FUN_00477250`, the map, and the map screen's debug key `W` (`FUN_004c7a90` → `FUN_004c7e80`, gated on
`controller+0x1048`, which `FUN_004757b0` sets to 0). So **the first Play of a session tests the key `_is_played`**.

Quirk: after a level has been played and the player returns to the menu (event `0xa`), `+0x1010` still holds `location0N`.
Play then tests `location0N_is_played`, which the level-start path manages (`FUN_00476800` sets it while deciding whether to
show a location's intro comic). Keep this behaviour for fidelity; it does not affect M2.

`endornot`: written as 0 by `FUN_0040ba60` (with `last_location`; per-user initialisation **(inference)**) and as 2 by
`FUN_00478e40` (with `last_location`; the game-completion path **(inference)**). Neither key appears in any shipped script,
so they are native-only prefs.

### 3.5 Leaving the intro comic (`OnSkipComics`, `FUN_00477ce0`, run11)

`scene_01/comics.sxm` calls `OnSkipComics()` from the `in_window_script` of its last state `the_end` (line 1858) and from its
skip button's `on_mouse_down` `window_script` (line 1887). The handler plays `stop_sfx` and `button_click`, then computes
`lvl = atoi(level_str + 6)` and `loc = atoi(location_str + 9)`, and branches:

- `loc == 4 && lvl != 0`: event `0x12` (final screen).
- `loc != 0 && lvl == 0`: `FUN_00476d80` (start that location's level directly).
- otherwise: event **`0xd`**, which moves the FSM 5 → 6 to the map.

After the intro comic both strings are empty, so `atoi` yields 0 and the comic ends on the map.

## 4. The loader: how `loading1` reaches `stoped`

The scene side, from `main_menu_screen.sxm` lines 191–262:

- `start` (100 ms, `out_window_script OnCheckPlayer()`) → `start1` (200 ms) → `start2` (400 ms fade-in) → `loading`
  (`in_script OnTexturesLoadingStart()`, no `sn`, so it waits).
- `stoped` (`out_sets`: `p11` frame `iload_rr_1` and the ambient objects to `play`; a 400 ms fade-out) → `normal` (hides
  `loading` and sets the six buttons to `normal`).

`OnTexturesLoadingStart` (`0x4c3460`, run2 and run15):

```c
this->loaded = 0;                                                  // +0x58
this->total  = loader->vtbl[0x0c]("common");                       // +0x54; loader = DAT_007fa384 (SDK asset loader)
loader->vtbl[0x20]("common", onProgress = 0x4c3520, onDone = 0x4c3610, ctx = this);
```

`"common"` is string 0x781350, the first `<section id="common" files_count="545">` of `scenes/load.xml`. That `vtbl[0x0c]`
returns `files_count` is an **(inference)** from the progress maths.

`onProgress` (`0x4c3520`): `++loaded`, find scene object `progress`, and set a 2-float field to `(0, loaded/total)`. This is
probably the image's `wr="0,0"` attribute **(inference)**. Then refresh the object if it is attached.

`onDone` (`0x4c3610`, run1):

```c
obj = scene->Find("loading1");                    // 0x781358
if (obj) obj->vtbl[0x1c]("stoped");               // 0x781364: SetState
controller()->FUN_0047d8f0();                     // ESI = &DAT_007fb658
```

`FUN_0047d8f0` (run3 and run9) then does three things:

1. It creates `CanlMapScreen` and loads `scenes/map_screen/map_screen.sxm` into `+0x9ec`.
2. It creates `CanlLoadingScreen` and loads `scenes/loading/loading.sxm` into `+0x9fc`.
3. It calls `FUN_0047d990`, which loads `configs/config.xml` into the `+0x100c` object (`MessageBox "ERROR: Can't load config"`
   on failure).

So the map screen always exists before Play becomes clickable. `stoped` takes at least 400 ms to reach `normal`, and the buttons
are `disabled` with `ht="0"` until then.

`OnCheckPlayer` fires on leaving `start`, roughly 100 ms after the menu appears and before loading ends. It only queues Lua
in `gCommandQueue`, so the first-run name modal runs in Main while the scene keeps loading and animating behind it.

## 5. What the port must do (M2)

- `GameController` (a Rachel module class, not Lua) with the states, the table in §3.3 (at least the rows for events 2, 5, 8 and
  `0xd`), `postEvent`, and the screen slots. Ignore unmatched events.
- `OnTexturesLoadingStart` → start (or fake) loading `common`. Completing on the next tick is acceptable; avoid calling `SetState`
  re-entrantly from inside the `loading` state's `in_script`. Then run `onDone` exactly as above: `loading1 := stoped`, then
  create the map and loading screens. Loading `config.xml` can be deferred to M4.
- `OnPlay` → `postEvent(2)` → the Play handler of §3.4. That needs per-user int prefs (`GetInt`/`SetInt` with a user scope)
  for `curuser`, `_is_played` and `endornot`. The engine's `ScriptSink::userPref` is string-only today.
- `OnSkipComics` (controller callback) → the branch of §3.5.
- Delete the `unloading` path from the plan; nothing triggers it.

## 6. M2 acceptance criterion: "Play advances past the menu"

**New player (mandatory).** In a headless run with an empty `--userdir`:

1. The splash ends and the name is entered (`entername.lua` from `OnCheckPlayer`).
2. `loading1` reaches `normal` and `b_play` is `normal`.
3. A left click (down, then up) at `b_play` (672,186) produces, within 2 frames of the mouse-up:
   - the FSM transitions **1 →(2)→ 9 →(8)→ 5**, in that order and exactly once each;
   - the active screen is a `CanlComicsScreen` whose scene is **`scenes/comics/scene_01/comics.sxm`**, and the main-menu screen
     is deactivated (no longer drawn or hit-tested);
   - the current user's int pref **`_is_played` = 1** is saved to disk.

**Returning player (same check, second phase).** Re-run with the same `--userdir`, so there is no name entry and `curuser`
already exists. The Play click produces **1 →(2)→ 9 →(5)→ 6**, and the active screen is the `CanlMapScreen` loaded from
**`scenes/map_screen/map_screen.sxm`**. A placeholder map screen is acceptable in M2 as long as it is the object created at
loading-done.

Suggested log lines for `engine/tests/check_rachel_menu.py` to match:

```
[rachel] fsm 1 -(2)-> 9
[rachel] fsm 9 -(8)-> 5
[rachel] screen CanlComicsScreen scenes/comics/scene_01/comics.sxm
```

On the second run, the last two lines are `fsm 9 -(5)-> 6` and `screen CanlMapScreen scenes/map_screen/map_screen.sxm`.

Optional, recommended once the comic renders: letting `scene_01` run to `the_end`, or pressing its skip button, logs
`fsm 5 -(0xd)-> 6` and swaps to the map.

## 7. Addresses

| VA | What |
|---|---|
| 0x408b40 | controller singleton getter (`&DAT_007fb658`) |
| 0x475220 | controller constructor (zeroes `+0x1010` = 0x7fc668), calls 0x4757b0 |
| 0x4757b0 | controller init: transition table, controller Lua callbacks (`OnCheckPlayer`, `OnSkipComics`, ...) |
| 0x476410 | build the main menu, state = 1 |
| 0x476600 | `PostEvent(event)` |
| 0x476690 | → map (events 5 and `0xd`) |
| 0x476730 | `OnCheckPlayer` |
| 0x477670 | → intro comic `scene_01` (event 8) |
| 0x477770 | Play handler (event 2): new or returning |
| 0x477ce0 | `OnSkipComics` |
| 0x478050 | controller update (200 ms boot delay, loader tick) |
| 0x47d8f0 | loader-done: create map and loading screens, `config.xml` |
| 0x4c2d10 | main-menu callback binder |
| 0x4c31e0 | `OnPlay` |
| 0x4c3460 | `OnTexturesLoadingStart` |
| 0x4c3520 | loader progress callback (`progress` object) |
| 0x4c3610 | loader done callback (`loading1` → `stoped`) |
| 0x4d1030 | screen factory lookup by class name |
| 0x5570f0 / 0x557570 | prefs `GetInt` / `SetInt` |

Strings (VA): `OnPlay` 0x781208, `OnTexturesLoadingStart` 0x78126c, `common` 0x781350, `loading1` 0x781358, `stoped` 0x781364,
`OnCheckPlayer` 0x77e150, `_is_played` 0x77e4b8, `curuser` 0x7798a4, `endornot` 0x779afc, `last_location` 0x779b08,
`stop_music` 0x779e68, `CanlMapScreen` 0x77ee2c, `scenes/map_screen/map_screen.sxm` 0x77ee3c, `CanlComicsScreen` 0x77e598.
The report's `main_menu_screen.sxm` at file 0x37e318 is the tail of the full path
`scenes/main_menu_screen/main_menu_screen.sxm` at file 0x37e300 (VA 0x77e300). That is the only copy in the EXE, and
`FUN_00476410` pushes it at 0x476460, so 0x77e318 itself has no xref.
