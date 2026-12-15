# Plaits DSP

The desktop DSP sources are from [PlaitsVST 5ff03e7](https://github.com/masseyis/plaits-vst/tree/5ff03e7cefab044716e093189b1e3123f0a5fe5c/src/dsp)
and include Mutable Instruments Plaits and stmlib by Emilie Gillet and contributors.
The stmlib random generator uses per-thread state in Shepherd. Shepherd changed `voice.h` and `voice.cpp`
to offer all 24 models, the modulation amounts, a pitch offset and the OUT / AUX mix.
