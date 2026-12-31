# 音效 presets

The player's 「音效」 popup. Each preset is an mpv `af` lavfi chain labelled `@hxmitemite-fx`, appended after the user's own `af` (mpv.conf); switching sets `af` while playing, so mpv rebuilds only the audio filters and playback goes on. The chains live in `src/core/AudioEffect.cpp`; the choice is remembered per kind of video (anime folders vs everything else), both starting on 原声

| Preset | Chain | For |
|---|---|---|
| 番剧 | presence +2.5 dB at 3 kHz, soft-knee 2:1 compressor above -24 dBFS (+6 dB makeup), slow `dynaudnorm` (about 8 s window, at most +9.5 dB) | quiet dialogue comes up, an OP or an explosion keeps its punch because the gain moves over seconds |
| 真人 | 70 Hz high-pass, -1.5 dB at 250 Hz, +3.5 dB at 3.2 kHz, 2.5:1 compressor above -20 dBFS, faster `dynaudnorm` (about 4 s, up to +18 dB) | a quiet speaker and a loud one end up close |
| 环绕 | `aformat` to 7.1, then `sofalizer` with the bundled SADIE II KU100 HRIRs (`third_party/sofa`), LFE -3 dB | 5.1 / 7.1 on headphones; a stereo track keeps a front image |
| 原声 | nothing | |

Every chain ends in `alimiter` at -2 dBFS. It limits each channel and mpv may downmix 5.1 to stereo after it; the extra 1 dB keeps the true peak at or under -1 dBTP. sofalizer takes 3 dB off per input channel, so the 7.1 `aformat` in front makes one gain (+21 dB) right for every layout

## Measurements

`scripts/audio-eval`: `synth.py` builds three 40 s, 48 kHz test programmes from two mono read-speech clips (番剧-like stereo: dialogue at about -31 and -37 LUFS, a -15 LUFS OP-style music block with kicks, a -0.3 dBFS low explosion; 真人-like stereo: four speakers between -20 and -32 LUFS over a quiet bed; a 5.1(side) film: dialogue in the centre, music front, a car panning through the surrounds, the explosion in the LFE); `run.py` renders each through each preset with ffmpeg (5.1 downmixed with `-ac 2` after the chain, as mpv does for a stereo device) and reads `ebur128` (BS.1770 integrated loudness, LRA, true peak) over the whole and per segment; `spectra.py` compares octave bands on a dialogue segment. ffmpeg 7.1 in a container, no playback

Loudness (LUFS), LRA (LU), true peak (dBTP):

| Programme | Preset | I | LRA | TP | Segments |
|---|---|---|---|---|---|
| 番剧 stereo | 原声 | -15.2 | 23.5 | -0.1 | dialogue -34.5 / -37.9, music -14.7, boom -26.6 |
| | 番剧 | -20.4 | 14.3 | -3.1 | dialogue -27.8 / -29.4, music -17.8, boom -27.9 |
| | 真人 | -19.7 | 16.1 | -4.1 | dialogue -22.5 / -23.0, music -17.5, boom -24.9 |
| | 环绕 | -15.3 | 23.5 | -1.0 | dialogue -32.1 / -37.6, music -14.6, boom -24.0 |
| 真人 stereo | 原声 | -23.9 | 13.6 | -9.7 | speakers -19.7 / -31.9 / -23.6 / -29.6 |
| | 番剧 | -22.1 | 6.9 | -6.7 | speakers -19.7 / -23.2 / -21.0 / -21.4 |
| | 真人 | -21.4 | 4.1 | -5.1 | speakers -20.5 / -20.9 / -20.8 / -20.9 |
| | 环绕 | -21.4 | 16.1 | -7.0 | speakers -17.4 / -31.8 / -21.3 / -29.4 |
| 5.1 film | 原声 (downmix) | -15.6 | 22.8 | -0.1 | dialogue -31.0 / -36.9, music -14.7 |
| | 番剧 | -16.9 | 17.8 | -1.1 | dialogue -23.8 / -27.6, music -14.5 |
| | 真人 | -16.2 | 18.3 | -1.3 | dialogue -18.4 / -20.2, music -14.1 |
| | 环绕 | -15.8 | 23.8 | -1.0 | dialogue -28.8 / -38.1, music -14.6 |

- 番剧 lifts the two dialogue scenes 6.7 and 8.5 dB and lowers the music block 3 dB: the dialogue-to-music gap shrinks from about 21 LU to 11, LRA from 23.5 to 14.3; 真人 narrows it to about 5 and evens four speakers 12 dB apart to within 0.4 dB
- Every processed output stays at or under -1.0 dBTP, the 5.1 downmixes included
- 环绕 lands within 0.3 LU of plain stereo playback for stereo and 5.1 (and 7.1, 5.1 back and mono in a noise test)
- Spectra, octave bands relative to the 1 kHz change on dialogue: 番剧 +0.6 to +2.1 dB at 2 to 4 kHz; 真人 +1.4 to +3.0 dB at 2 to 4 kHz and -2.5 to -4.1 dB at 63 Hz; 环绕 shows the KU100 head's colouring (those HRIRs are not diffuse-field equalised), from -6.1 to +6.8 dB per band

## Tests

`tests/tst_audiofx.cpp`: preset names, each graph's filters and limiter, mpv `%length%` quoting after the user's chain, ffmpeg running every graph on a 5.1 track with the SOFA under a path holding `, ' [ ] ; :`, and a headless player switching presets on a playing 5.1 file (mpv outputs 2 channels under 环绕, 6 again under 原声, same file throughout)
