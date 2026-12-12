# Rachel's Retreat CADI audio

The bank is `RachelsRetreat11-18.CAD`, a sibling of `assets/`, not `assets/cadi/`. `AssetFS` mounts a `*.CAD`
in the parent of `--assets` when `assets/cadi/` is absent. Loose `cadi/audio/` still wins, as it does for
Chocolatier. The container's Oggs are served as `cadi/audio/<basename>.ogg`. The project's XML entry is
served as `cadi/project.xml`. `CadiApi.dll` is not loaded.

## What a cue plays

`cadiAudioEvents` walks the project from each SFX mixer channel (`New Mixer 2`), each environment channel
(`New Mixer 3`) and each arrangement clip. The walk is depth-first in SoundList order and stops at the first
sample. A `.wav` name in the project is the `.ogg` of the same stem in the bank.

| Cue | Kind | File |
| --- | --- | --- |
| `button_click` and the other SFX channels | one-shot, SFX group | the channel's sample (`button_click.ogg`, `client_finish.ogg`, `client_place.ogg`, …) |
| a channel whose sample loops, or whose name ends in `_loop` | looping SFX | that sample (`Gyro_loop.ogg`, …) |
| `bamboo_environments` and the EXE's `bamboo_environment` | music-channel loop | `BambooIsland.ogg` |
| `tokyo_environment` | music-channel loop | `TokyoRain.ogg` |
| `newage_environment` | music-channel loop | `NewAgeContemp.ogg` |
| `asian_environment` | music-channel loop | `mystic.ogg` |
| `roman_environment` | music-channel loop | `RomanBath.ogg` |
| `menu_music` | music-channel loop | `UI_Music1_3.ogg` |
| `nirvana_mode_N`, `tokyo_mode_N`, `roman_mode_N`, `indian_mode_N`, `tropical_mode_N`, `new_age_mode_N` | music-channel loop | the first stem of that arrangement only |
| `stop_music` | stop | the music channel |
| `stop_environments`, `stop_waves` | stop | the environment voice (unused by this table; beds are on the music channel) |
| `stop_sfx` | stop | every looping SFX voice |
| `stop_<name>` | stop | that one event, when the scene names it |
| `Music Volume`, `Sfx Volume`, `Environments Volume` | silent | the options sliders write the mixer instead |

`soundlevel` is the SFX group. `musiclevel` is the music channel. Both are the M5 per-mille prefs. `options.lua`
has no mute checkbox; `soundoff` still mutes the master if it is set.

The menu plays `menu_music` when it is shown. A level plays its environment bed once, when the clock starts.
Retry leaves that bed running. Returning to the map posts `stop_music`, `stop_environments` and `stop_sfx`
before the map is shown. A service seats with `client_place` and finishes with `client_finish`.

## Not simulated

These are silent or simplified. They are not reported as unknown events when the table has a row for them.

- The rest of an arrangement after its first sample. Nirvana modes do not stack `nirvana1`–`nirvana7`. The same
  is true of the Tokyo, Roman, Indian, tropical and new-age modes.
- `tokyo_mode_3` and `tropical_mode_3` are strings in the EXE and have no arrangement clip in this CAD, so a
  `SoundEvent` of that name is unknown and silent.
- Delays, envelopes, randomizers, repeaters, mutual exclusion and the VST plugins in the project.
- `music_range_1` / `music_range_2` (`configs/config.xml`) do not change the bed as the nirvana count grows.
- `stop_sfx` does not cut a one-shot that has already started. Looping SFX are tagged and do stop.
- Headless runs do not decode music streams (`setSkipDecode`). The play and stop lines are still logged. One-shots
  are decoded. A windowed run uses the audio device when one opens.

The level, menu and map calls that post these events are in `GameController::toMap`, `MainMenuScreen::activate`
and `LevelScreen::open`.
