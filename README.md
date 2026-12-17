# Spellbound TrueSight

*"See Through Every Mix"*

This is a realtime audio analyzer plugin for DAWs designed to check mix against standards.

## What it does

Detect mix issues and emit advices to help achieve good mix / master. It should be used as pre-mastering indicator.

- detect MONO compatibility issues (sound cancelation issues per band (sub, lows, low mids, mids, hi mids, highs, air))
- detect EQ issues (per band level with psychoacoustic perception such as muddiness, crispiness, ...)
- detect spectrum fullness
- detect Energy level issues (energy range)

## Reference presets

The plugin compares the mix with your own reference presets. **No preset ships
with it**: build them with Codex/MasterTweak into
`~/.local/share/spellbound/presets`. `/usr/share/spellbound/presets` and,
read-only, `~/.config/MixAdvice/Presets` are read too (your copy wins on a
duplicate name). Press Rescan after adding one. Without a preset the plugin only
shows measurements.

## Good to know

- Projects saved by earlier builds store only a preset index, which now points
  into your own library: re-select the preset.
- Host automation on the preset parameter overrides the preset name restored
  with the project.
- Integrated loudness resets when the host transport starts, or with the reset
  button.
- The 1.5x and 2x zoom steps exceed a 1080p screen.
