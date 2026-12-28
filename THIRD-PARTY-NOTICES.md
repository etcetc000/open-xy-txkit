# Third-party notices

## TX6 engines

The TX6 engines (`engines/tx6bd.hpp`, `tx6sd.hpp`, `tx6lt.hpp`,
`tx6ht.hpp`, `tx6ch.hpp`, `tx6oh.hpp`, `tx6cy.hpp`, `tx6cp.hpp`) and their
shared code (`engines/tx6a_common.hpp`, `engines/tx6b_common.hpp`) are ports of
the TX6 packages (Simple606-inspired, version 2.1), including the packages'
own tables and their parameter records (labels, defaults, ranges and conversions,
in `tools/kit.json`, and `kit.h` and `definition.json` made from them). Each
package's source carries the notice below; it is quoted here without the
source's comment markers.

```
MIT License

Copyright (c) 2026 Matthew Fecher (AnalogMatthew) - Core DSP Engine
Copyright (c) 2026 Fadedlimes - Plugin Wrapper & Application

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## TX8 and TX9

These are original fixed-point implementations by Open-XY contributors,
covered by the repository's MIT license. The design references were

- [Mutable Instruments Peaks](https://github.com/pichenettes/eurorack/tree/f4cfa7697095a28d292bff758beb51deb49b5a86/peaks/drums) for integer percussion synthesis and filtered noise
- [iO-808](https://github.com/vincentriemer/io-808/tree/e744408089a4a75dfd1a336937ffb930ec9c5e7d/src/synth/drumModules) for percussion tuning and signal paths
- [Nine-Oh-Nine](https://github.com/polem/nine-oh-nine/blob/ee092448c2d8f07dca1c5487d76f175c16bb0a7d/docs/fidelity-audit.md) for analog drum behavior and circuit measurements
- [Replicant909](https://github.com/DanimanX/Replicant909/tree/2bb0973dc412849c414e137c5a664803af32d232/Source/DSP) for swept oscillators and decaying resonances

No source code, coefficients, waveforms, sample ROMs or plugin binaries
from these projects are bundled. The single-cycle sine and exponential
coefficients come from the formulas in tools/waves.py at 44.1 kHz.
The drums contain no recordings.
