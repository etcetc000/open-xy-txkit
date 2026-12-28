# TX Kit verification

Run the SDK machine test with the firmware option and a pinned toolchain.
The suite exercises defaults, reuse across models, tail retirement, pad
mapping, control labels, encoder rows and display transitions. The sound
test checks every TX8 and TX9 control at each end of its range and tests
36 combinations per model for a non-silent attack and output headroom.

The initial host comparison at 44.1 kHz rendered 131,072 frames per
model at the default settings. All eight TX6 renders matched the prior
implementation exactly. The new TX8 and TX9 models have their own
tuning and envelopes. At default settings the strongest bass drum peaks
were near 50 and 60 Hz. The closed and open TX8 hats fell 30 dB from
their peak block RMS in approximately 52 and 534 ms. The cymbal lasted
about 1.62 seconds at the same threshold. The transient measurements
use 256-frame windows. They do not establish a listener preference.

For each release, profile the tagged code on the OP-XY with the SDK
drum benchmark. Check the mapped kit, repeated strikes, 16 voices of
the heaviest model, and the same workload with M3 enabled. Keep the
revision-specific CPU record with the catalog entry.

For an audition, start at low volume. Compare individual hits and
dense patterns, check the alternate controls and confirm that changing
a model leaves an already ringing tail alone.
