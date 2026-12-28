# TX Kit verification

Run the SDK machine test with the firmware option and a pinned toolchain.
The suite exercises defaults, reuse across models, tail retirement, pad
mapping, control labels, encoder rows and display transitions. The sound
test checks all 128 positions of every TX8 and TX9 control and tests
36 combinations per model for a non-silent attack and output headroom.
The kick, snare, rim, tom, conga, cowbell and clave tests also exercise
all combinations of the minimum and maximum control values. These
checks are independent of the private perceptual comparison.

The sound test also checks all 256 cells and all 4,096 fractional
positions in each packed wavetable. It compares against interpolation
between adjacent samples and checks both lanes of the TX8 snare's
sine and cosine table, including the last cell wrapping to zero.
Regenerate the tables with `python tools/waves.py`.

For L2 comparisons, confirm the loader placed the renderer and the
timed callback in L2. The stock drum diagnostic calls a linked callback
directly. Enabling the CPU extension alone does not establish where
that callback ran. Check the standalone machine file with the SDK
package verifier and record its L2 plan separately. The stock profiler
does not time file-loaded kits.

The tuned host comparison at 44.1 kHz rendered 131,072 frames per
model at the default settings. All eight TX6 renders matched the prior
implementation exactly. The new TX8 and TX9 models have their own
tuning and envelopes. At default settings the strongest bass drum peaks
were near 50 and 55 Hz. The closed and open TX8 hats fell 30 dB from
their peak block RMS in approximately 46 and 470 ms. The cymbal lasted
about 1.30 seconds at the same threshold. The transient measurements
use 256-frame windows. They do not establish a listener preference.

For each release, profile the tagged code on the OP-XY with the SDK
drum benchmark. Check the mapped kit, repeated strikes, 16 voices of
the heaviest model, and the same workload with M3 enabled. Keep the
revision-specific CPU record with the catalog entry.

For an audition, start at low volume. Compare individual hits and
dense patterns, check the alternate controls and confirm that changing
a model leaves an already ringing tail alone.
