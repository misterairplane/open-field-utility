# utility

![utility playing a sampled chord](media/utility.gif)

An effect pack for the OP-1 field, after Ableton's Utility: gain, pan, width and bass mono. Put it on any sound (shift + T3), on the master (the mixer's effect list), or on a wagon of fx train. A sound saved with utility plays dry on a unit that doesn't have the pack.

| Knob | Turn | Click |
| --- | --- | --- |
| blue | pan, 50 l – 50 r (default centre) | back to the centre |
| ochre | bass mono frequency, 50–500 Hz (default 120) | bass mono on/off |
| grey | width, 0–200 % (default 100); 200 % sounds like Ableton's 400 % | steps through 0, 100 and 200 % |
| red | gain, −inf to +35 dB (default 0 dB) | back to 0 dB |

Hold **shift** while turning for fine steps: 0.1 of pan, 1 Hz, 0.1 dB. Without shift the steps are 1, 5 Hz and 1 dB. Width moves in whole percent.

- **Glide:** gain, pan and width glide to a new value over about a quarter of a second, so turning them doesn't zipper.
- **The picture** shows the stereo field of utility's output: the mid goes up, the side goes across. Mono is a thin shape up the middle, a panned sound leans to its side, wide stereo spreads sideways and out-of-phase sound lies flat. The circle is full scale on both sides. It scales itself to the sound, so quiet sound fills it too.
- **The gain meter** lights red bars up to the gain, the 0 dB bar blue.
- **Bass mono** is a 24 dB-per-octave Linkwitz-Riley crossover: below the frequency the side is removed, and above it the stereo image is unchanged.
- **Switched off** (`T3` on the page), the page shows an FX OFF notice and the sound passes untouched.
- With every knob at its default, utility leaves the sound exactly as it is.

Needs base 65 or later.

## Building

```bash
python3 -I tools/gen_utility.py
```

```bash
python3 -I build.py --open-field ../open-field --out <a new folder> --remake
```

```bash
sh utility/tests/check.sh
```

`gen_utility.py` makes the tables and the page, `build.py` builds the pack against the open-field commit named in `open-field.json`, and `check.sh` tests the sound code on a computer.
