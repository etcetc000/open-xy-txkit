# TX Kit

TX Kit gives each of the OP-XY’s 24 pads an independent synthesized drum.
The 31 models share 16 voices. The screen highlights the active instrument
on a greyscale drum machine.

## Playing

Shift + 1 steps the key's model through all 31, in this order:

| Kit | Models |
| --- | --- |
| TX6 | BD SD LT HT CH OH CY CP |
| TX8 | BD SD RS CP LT MT HT LC MC HC CB MA CL CH OH CY |
| TX9 | BD SD CP RS LT MT HT |

Shift + 2 sets the key's stock choke group (NONE, 1..3; keys sharing one cut
each other; none by default). Shift + 3 sets the key's volume (`padVolume`: stock's per-pad gain, -30..+20
dB in 1 dB steps, 0 dB by default, saved with the key) and Shift + 4 its
random (`padRandom`, 0..100%): each hit moves each of the key's controls by up
to 32 steps scaled by it. Each key holds a model and its controls,
starting with pitch and decay, followed by the
engine's own controls in its order (2 to 6 controls). The four encoders edit the highlighted row.
Press any encoder to switch rows when the model has more than four controls.
Unused positions stay blank. Values run from 0 to 99, scaled from 0 to 127.

The greyscale panel shows the selected key's family, drum initials and name.
The highlighted channel follows the drum, including shared strips for toms
and congas, rimshot and claves, clap and maracas, and open and closed hats.
Step keys are decorative. The display receives no sequencer position.

Model and controls latch at each hit. Changes affect the next hit.

Default keys, from note 53: 808 BD, SD, HT, MT, LT, CP, RS, CB, CH, OH, CY,
CL, MA, HC, MC, LC; 909 BD, SD, CP, RS; 606 BD, SD, CH, OH. A key hit again
cuts its own tail with a short fade (`chokeSameKey`: one voice per pad). Check the choke group on each pad when adapting an existing project.

## Building and checking

This repository contains a single drum machine at its root. Use the
[Open-XY SDK](https://github.com/etcetc000/open-xy) with SDK 1.42 support.
From the SDK checkout, substitute the path to this repository for <kit>.

~~~sh
python sdk.py test --machine <kit>
python sdk.py compile --machine <kit> --out <output>
~~~

The engine and display regression tests live in tests/. The machine builds
from the checked-in tables and artwork. To regenerate the pad maps or panel
from the repository root, run the following commands.

~~~sh
python tools/make_kit.py
python tools/waves.py
python tools/make_panel.py <sdk>
~~~

See [verification](QA.md) for hardware checks and the scope of testing.

## Credits

See [third-party notices](THIRD-PARTY-NOTICES.md) for the origins of the
drum engines. The [MIT license](LICENSE) covers original Open-XY contributions.
