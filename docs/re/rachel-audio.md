# Rachel's Retreat CADI audio

The bank is `RachelsRetreat11-18.CAD`, a sibling of `assets/`, not `assets/cadi/`. `AssetFS` mounts a `*.CAD`
in the parent of `--assets` when `assets/cadi/` is absent. Loose `cadi/audio/` still wins, as it does for
Chocolatier. The container's Oggs are served as `cadi/audio/<basename>.ogg`. The project's XML entry is
served as `cadi/project.xml`. `CadiApi.dll` is not loaded.

## What a cue plays

`cadiAudioEvents` walks the project from each SFX mixer channel (`New Mixer 2`), each environment channel
(`New Mixer 3`) and each arrangement clip. The walk is depth-first in SoundList order. A cue that is not a
mode window plays the first sample. A `.wav` name in the project is the `.ogg` of the same stem in the bank.

A `*_mode_N` clip is a window on a shared arrangement (`TimeLineStartPosition` .. `TimeLineEndPosition`).
The cue plays every loop-box stem whose own window overlaps that clip, layered and looped, and crossfades
with the clip's `MasterModeFadeTime` / `SourceModeFadeTime`. In this bank each retail mode window holds one
stem, so the cue switches to that stem instead of always playing the arrangement's first sample. A window
that covers two stems layers both (the mixer allows nine). Stems outside the window belong to the other modes.
Mode clips and `menu_music` do not pass through a Delay, a Repeater or a RandomSelector. SFX channels and
the environment channels do.

## Delay, repeater, selector

There is no `PlayerType` named Delay. A delay is a `Repeater` whose `Caption` is `Delay`
(`Immediate`, `IntervalMin`, `IntervalMax`, `RepeatsMin`, `RepeatsMax`). In this bank every one of those
is `Immediate=true`, interval 0..1000 ms, and one repeat. `Immediate` means the interval is not a pre-roll
(the same reading as `docs/re/audio.md`: the delay repeater is effectively immediate). The cue logs
`[audio] <name> delay 0 ms` and plays the child at once. A delay with `Immediate` false, or with the
element omitted, waits a uniform draw in `[IntervalMin, IntervalMax]` milliseconds and logs that number.
`stop_sfx`, `stop_music` or `stop_<name>` drops a hit that has not started yet.

The next node is a plain `Repeater` (no caption). This bank's plain repeaters omit `Immediate` and set
repeats to 1 and the interval to 0..1000. A missing `Immediate` does not hold the first hit; the interval
is the gap before a later repeat. One repeat therefore logs `[audio] <name> repeat 1/1` and plays once.
`RepeatsMin`..`RepeatsMax` above 1 plays that many times, logging `[audio] <name> repeat k/n` on each hit,
with a fresh draw of the interval between them. Explicit `Immediate=false`, and no Delay node in front,
holds the first hit for one gap.

A `RandomSelector` picks one entry of its child mixer's `SoundList` (a `Randomizer` with its own
`SoundList` uses the same rule). One child is that child: every environment bed in this bank logs
`[audio] <name> random <branch>` and plays the sample that branch reaches (`BambooIsland` for
`bamboo_environment`, and the singular alias the EXE posts). Two or more children follow the selector
rule in `docs/re/audio.md`: not the child picked last time, and not a child whose voice is still playing.
The log names the branch; the oneshot or music file is that branch's sample. A `Randomizer` with only a
`ChildName` is a pitch/volume vary: `VolumeVaryMin/Max` scales gain as
`channelVolume × (1 - volvary·u)`; `PitchVaryMin/Max` is logged when non-zero but not applied to PCM
(the mixer has no rate control). This bank's live cues have zero vary.

An `Envelope` with `Attack`/`Release` sets the cue's fade-in/out (environment beds: **1001 ms** both
ways; the music file log shows `fade 1001/1001`). SFX envelopes in this bank omit those fields.

`New Mixer 3` (the five `*_environments` channels) has `MutualExclusionEnabled`. Starting one exclusive
bed while another exclusive name is still remembered logs
`[audio] <name> exclude <previous>`. Re-posting the same bed while its MusicFile is still current is
ignored. A mode arrangement may replace the bed on the music channel without clearing that exclusive
name, so a later bed still excludes the earlier one.

`Music Volume`, `Sfx Volume` and `Environments Volume` log `[audio] <name> -> volume` when posted.
The options sliders still write the mixer levels directly.

| Cue | Kind | File |
| --- | --- | --- |
| `button_click` and the other SFX channels | one-shot, SFX group | the channel's sample (`button_click.ogg`, `client_finish.ogg`, `client_place.ogg`, …) |
| a channel whose sample loops, or whose name ends in `_loop` | looping SFX | that sample (`Gyro_loop.ogg`, …) |
| `bamboo_environments` and the EXE's `bamboo_environment` | music-channel loop | `BambooIsland.ogg` |
| `tokyo_environment` | music-channel loop | `TokyoRain.ogg` |
| `newage_environment` | music-channel loop | `NewAgeContemp.ogg` |
| `asian_environment` | music-channel loop | `mystic.ogg` |
| `roman_environment` | music-channel loop | `RomanBath.ogg` |
| `menu_music` | music-channel loop | `UI_Music1_3.ogg` (first sample; the menu arrangement has one stem) |
| `nirvana_mode_N` | layered music loop | the Nirvana stem in that mode's window (`nirvana1.ogg` … `nirvana7.ogg`) |
| `tokyo_mode_1`, `tokyo_mode_2` | layered music loop | `tokyo1.ogg`, `tokyo2.ogg` |
| `tokyo_mode_3` | alias of `tokyo_mode_2` | `tokyo2.ogg` (no mode-3 clip in this CAD) |
| `roman_mode_N`, `indian_mode_N`, `new_age_mode_N` | layered music loop | `romanN.ogg`, `indianN.ogg`, `newageN.ogg` |
| `tropical_mode_1`, `tropical_mode_2` | layered music loop | `tropical1.ogg`, `tropical2.ogg` |
| `tropical_mode_3` | alias of `tropical_mode_2` | `tropical2.ogg` (no mode-3 clip in this CAD) |
| `stop_music` | stop | the music channel |
| `stop_environments`, `stop_waves` | stop | the environment voice (unused by this table; beds are on the music channel) |
| `stop_sfx` | stop | every looping SFX voice |
| `stop_<name>` | stop | that one event, when the scene names it |
| `Music Volume`, `Sfx Volume`, `Environments Volume` | silent | the options sliders write the mixer instead |

`soundlevel` is the SFX group. `musiclevel` is the music channel. Both are the M5 per-mille prefs. `options.lua`
has no mute checkbox; `soundoff` still mutes the master if it is set.

The menu plays `menu_music` when it is shown. A level plays its environment bed once, when the clock starts,
then posts the mode for the current nirvana percent (`SpaSim::syncMusic`). Both use the music channel, so the
mode replaces the bed. Retry leaves that mode running and does not post a lower band again. A later band still
advances. Returning to the map posts `stop_music`, `stop_environments` and `stop_sfx` before the map is shown.
A service seats with `client_place` and finishes with `client_finish`.

`music_range_1` and `music_range_2` (`configs/config.xml`, retail 25 and 50) are percents of the level's
`<client_nirvana>` goal. The percent is `(int)(nirvana * 100 / goal)`, matching the EXE's float divide and
truncate. Below range 1 the cue is mode 1, from range 1 until range 2 it is mode 2, and at range 2 and above
it is mode 3. Bamboo (`location00`) posts `nirvana_mode_N`. Tokyo, New Age, Asian and Roman post
`tokyo_mode_N`, `new_age_mode_N`, `indian_mode_N` and `roman_mode_N`. The line is
`[rachel] music_range percent=<n> band=<0|1|2> <event>`.

A finished client also takes a free seat in `configs/nirvana_rooms/<location><level>.xml` (`<pos x y w h neighbors>`).
How full that room is picks a band of the twelve vectors baked into the EXE at `0x77fe44` (`1,4,7` through
`2,3,5,6,7`). Counts at or under `nirvana_music` `client_count_medium` (10) use the first four, counts at or under
`client_long` (20) use the next four, and a fuller room uses the last four. The EXE rolls one vector inside the
band; this port does the same with `script::Rng` (`pickNirvanaMusicVector`) and logs
`[rachel] nirvana_room vector_pick band=<0|1|2> index=<0..3> absolute=<0..11> vector=<list>`.
Headless `--seed 1` picks low-band index 1 → `2,5,7`. The EXE's index is
`trunc((unsettled / occupied) * length)` and it posts only when that index rises. This port advances one vector
entry per finished client instead (clamped to the vector). On `2,5,7` that is modes 2, then 5, then 7.
The log is
`[rachel] nirvana_room step=N/7 seats=<filled>/<cap> vector=<list>`. Occupancy may also log
`[rachel] nirvana_room music nirvana_mode_N` when that cue is posted. `SpaSim::syncMusic` posts
`nirvana_mode_N` only when N is above the `music_range` mode for the current nirvana percent, and a retry
does not post a lower step.

Bamboo (`musicFamily` `nirvana`) shares the Nirvana arrangement with the spa bed, so occupancy advances
`nirvana_mode_N` during play. Tokyo, New Age, Asian and Roman keep their spa family (`tokyo_mode_N`,
`new_age_mode_N`, `indian_mode_N`, `roman_mode_N`) while clients sit; opening the Nirvana Room overlay
(`OnToNirvanaRoom`) posts the current `nirvana_mode_N`, and leaving (`OnExitFromNirvana` / `OnSkipNirvana`)
logs `[rachel] music_restore <family>_mode_N` and returns to the location arrangement for the current band.
On Bamboo level 1 the room has 10 seats; with seed 1 the low vector is `2,5,7`, so three finished clients
log steps 2, 5 and 7 and the bed moves to `nirvana_mode_5` then `nirvana_mode_7` after the range has logged
modes 1–3. An unserved leave applies the archetype `loss_nirvana` tip. R7 draws occupied cushions from
`locationXXnir.sxm`.

Bamboo uses the Nirvana arrangement rather than the EXE's location-0 trio, which is `tropical_mode_1..3`.
`nirvana_mode_1` through `nirvana_mode_7` are in the bank, one stem each. `tokyo_mode_3` and
`tropical_mode_3` are strings in the EXE and have no arrangement clip in this CAD. Posting either name
plays that family's mode 2 and logs `[audio] tokyo_mode_3 alias tokyo_mode_2 (missing from CAD)` (the
tropical line is the same shape). The table lookup for those two names stays empty; the alias is applied
when the SoundEvent is posted. No sample is invented for them.

## Not simulated / residual gaps

These are silent or simplified. They are not reported as unknown events when the table has a row for them.

- Stems that sit outside a mode's window. They are the other modes of the same arrangement, not a skipped
  layer of this cue.
- Randomizer pitch: non-zero `PitchVary*` is logged as `pitch vary N (not applied)`; the sample rate is
  unchanged. This bank's live cues have zero pitch vary.
- VST instrument/effect plugins, VST programs, and MIDI clips/resources in `project.xml` are not on any
  MixerChannel or ArrangementClip path used by Rachel `SoundEvent`s. Bit-identical VST processing is out
  of scope (R15 documents the gap under `work/r15/acceptance/gaps.txt`). The orphan
  `MutualExclusion` PropertySet is unused; exclusion that matters is `New Mixer 3`'s flag.
- `tokyo_mode_3` and `tropical_mode_3` have no clip of their own. A post aliases to mode 2 of the same
  family, as above. Nothing in this port invents a sample for them.
- Nirvana-room cushion sprites. The seat count, the step log and the mode cues above are run.
- `stop_sfx` does not cut a one-shot that has already started. Looping SFX are tagged and do stop.
- Headless runs do not decode music streams (`setSkipDecode`). The play and stop lines are still logged. One-shots
  are decoded. A windowed run uses the audio device when one opens.

The level, menu and map calls that post these events are in `GameController::toMap`, `MainMenuScreen::activate`
and `LevelScreen::open`.
