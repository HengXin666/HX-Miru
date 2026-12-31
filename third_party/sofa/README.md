# Bundled HRIRs

Used by the player's 环绕 音效 preset (`src/core/AudioEffect.cpp`, ffmpeg `sofalizer`), installed to `share/hx-mitemite/sofa`

| File | Upstream | Version | License |
|---|---|---|---|
| `sadie2-d1-horizontal.sofa` | SADIE II Database, subject D1 (Neumann KU100), 48 kHz 256-tap HRIR SOFA, https://www.york.ac.uk/sadie-project/database.html | file metadata DateModified 2020-05-13 (release 1.4) | Apache-2.0, `LICENSE.SADIE-II` |

Modified: only the 72 measurements at 0° elevation, every 5° of azimuth, are kept (`scripts/make-sofa.py`), the directions sofalizer looks up for 2.0 to 7.1 layouts; 138 KB instead of 40 MB

SADIE Database Copyright 2018 The University of York. This product includes data developed at The Audio Lab, University of York, UK (Cal Armstrong, Lewis Thresh, Gavin Kearney) as part of the SADIE Project. Paper: A Perceptual Evaluation of Individual and Non-Individual HRTFs: A Case Study of the SADIE II Database, DOI 10.3390/app8112029
