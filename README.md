# Spellbound TrueSight

*"See Through Every Mix"*

This is a realtime audio analyzer plugin for DAWs designed to check mix against standards.

## What it does

Detect mix issues and emit advices to help achieve good mix / master. It should be used as pre-mastering indicator.
Compares the mix with your own reference presets (MixAdvice XML files), read at load time from `~/.local/share/spellbound/presets`, `/usr/share/spellbound/presets` and, read-only, `~/.config/MixAdvice/Presets` (your copy wins on a duplicate name). No preset is bundled.


- detect MONO compatibility issues (sound cancelation issues per band (sub, lows, low mids, mids, hi mids, highs, air))
- detect EQ issues (per band level with psychoacoustic perception such as muddiness, crispiness, ...)
- detect spectrum fullness
- detect Energy level issues (energy range)


