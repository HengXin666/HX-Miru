# Bundled mpv shaders

Used by the player's 画质增强 presets (`src/core/VideoEnhance.cpp`), installed to `share/hx-mitemite/shaders`. Files are upstream copies, unmodified except where the table says

| Files | Upstream | Version | License |
|---|---|---|---|
| `Anime4K_*.glsl` (fast M/S, and VL for the 高 level) | https://github.com/bloc97/Anime4K | v4.0.1 release (`Anime4K_v4.0.zip`, sha256 `139cd282086457c5adc79caf7b75b8b825091d71c9b54958c18745fea62d7ed7`) | MIT, `LICENSE.Anime4K` |
| `ArtCNN_C4F16_DS.glsl` | https://github.com/Artoriuz/ArtCNN, `GLSL/ArtCNN_C4F16_DS.glsl` | v1.6.2 (`f606e1f`); the 8 `//!WHEN` thresholds changed from 1.3 to 1.0 so it runs at any upscale (`sed 's|/ 1.3 >|/ 1.0 >|g'`); the last pass (Depth-To-Space) writes LUMA back with `//!COMPONENTS 1` instead of 4, as vo_gpu (libmpv's render API) packs the planes into one vec4 and aborts past 4 components, where upstream targets vo=gpu-next | MIT, `LICENSE.ArtCNN` |
| `KrigBilateral.glsl` | https://gist.github.com/igv/a015fc885d5c22e6891820ad89555637 | gist revision `038064821c5f768dfc6c00261535018d5932cdd5` | LGPL-3.0-or-later (header of the file), `COPYING.LGPL-3`, with the GPL-3.0 it extends in `COPYING.GPL-3` |
