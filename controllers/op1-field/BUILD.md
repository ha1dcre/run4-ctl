# Build RUN4 FIELD

Use Python 3, Open Field with the Blackfin toolchain, and the separately distributed **RUN4 CTL SDK 0.2.1**. The build targets OS 1.7.3. [Open Field build guide](https://github.com/LaP0573/open-field/blob/main/docs/build.md) · [RUN4 CTL SDK 0.2.1](https://github.com/ha1dcre/run4-ctl/releases/tag/sdk-v0.2.1)

1. Prepare an Open Field checkout and install the Blackfin toolchain as described in its guide.
2. Download `run4ctl-sdk-0.2.1.zip` from the SDK release and extract it.
3. Run this command from the RUN4 Control repository root.

```sh
python3 controllers/op1-field/build.py --open-field /path/to/open-field \
  --sdk /path/to/run4ctl-sdk-0.2.1 --out "RUN4 FIELD.pack"
```

The build copies six SDK C and header files into a temporary directory, builds them along with the adapter, and checks the resulting pack. The official SDK archive includes `src/r4p.c`, `src/r4p.h`, `sdk/src/` and `sdk/include/`.

`tests/emulator_smoke.py` exercises the adapter through the emulator's USB MIDI socket. It requires a local OP-1 Field emulator setup with a compatible firmware image, an emulator disk and `base.pack`. From the repository root, run `python3 controllers/op1-field/tests/emulator_smoke.py --help` for the inputs.
