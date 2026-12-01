# RUN4 Control

Use a hardware controller with RUN4 on iPad and iPhone, or build your own with the MIT-licensed RUN4 Controller SDK.

[Controllers](#controllers) · [Download the SDK](https://github.com/ha1dcre/run4-ctl/releases/download/sdk-v0.2.1/run4ctl-sdk-0.2.1.zip) · [Build a controller](#build-a-controller-for-run4)

## Controllers

### M-VAVE FM-1

![RUN4 Tape waveform and parameter controls in the FM-1 simulator](tests/screens/tape_view.png)

RUN4 mode gives you the app's parameters, transport, and Tape waveform on the FM-1. The firmware also has standalone **Synth**, **AMB**, and **DUB** modes. Press **SEL + HOME** to cycle through them.

For RUN4 on iPad or iPhone, use the USB firmware package. Back up your FM-1, connect it over USB, and open **Settings → MIDI → FM-1 Firmware** in RUN4. [Download FM-1 firmware](https://github.com/ha1dcre/run4-ctl/releases/tag/v0.9.4) · [FM-1 manual](docs/MANUAL.md)

### Teenage Engineering OP-1 Field

![RUN4 Tape waveform and parameter controls in the OP-1 Field simulator](docs/op1-field/images/tape.png)

RUN4 FIELD adds a USB-MIDI controller to the OP-1 Field through Open Field. Use its four encoders to adjust RUN4 parameters, and see the Tape waveform or piano roll on the device. It requires OP-1 Field OS **1.7.3** and Open Field.

[Download RUN4 FIELD](https://github.com/ha1dcre/run4-ctl/releases/download/op1-field/RUN4-FIELD.zip) · [Installation and manual](docs/op1-field/README.md) · [Adapter source](controllers/op1-field/)

## Build a controller for RUN4

Have an FM-1 firmware project, a MIDI controller with encoders, or a board with a display? Add a RUN4 page alongside your instrument. RUN4 sends parameter names, values, transport state and LED feedback. Your device sends the controls you map and draws the interface however you like.

- **Start with a working C99 session.** It handles the handshake, MIDI/SysEx parsing, parameter pages, lists and keyboard MIDI. It uses static allocation and supports C++ linkage.
- **Bring your own transport and UI.** Map your buttons, encoders and keys, connect your MIDI input and output, and draw the page on your own display.
- **Keep your instrument.** Add controller mode alongside your existing synth, sequencer or firmware. The SDK is a standalone package with its own MIT licence.

### Run the example on your computer

Download [`run4ctl-sdk-0.2.1.zip`](https://github.com/ha1dcre/run4-ctl/releases/download/sdk-v0.2.1/run4ctl-sdk-0.2.1.zip) and optionally verify it with the [SHA-256 file](https://github.com/ha1dcre/run4-ctl/releases/download/sdk-v0.2.1/run4ctl-sdk-0.2.1.zip.sha256). Extract it and run the example.

```sh
cd run4ctl-sdk-0.2.1
make -C sdk test example
```

The example runs a controller and a small host in the same process. Watch them exchange a Tape page, knob input and the corresponding value update. The final line is `minimal example: OK`. You need Make, Python 3, a C99 compiler and a C++11 compiler for the linkage test. The example runs entirely on your computer.

[Integration guide](https://github.com/ha1dcre/run4-ctl/blob/sdk-v0.2.1/sdk/INTEGRATION.md) · [MIDI stack setup](https://github.com/ha1dcre/run4-ctl/blob/sdk-v0.2.1/sdk/MIDI-STACKS.md) · [Minimal example](https://github.com/ha1dcre/run4-ctl/blob/sdk-v0.2.1/sdk/examples/minimal.c) · [Public C API](https://github.com/ha1dcre/run4-ctl/blob/sdk-v0.2.1/sdk/include/run4ctl.h)

The session helper defaults to **controller profile 1.2**. Opt in to Tape waveform, meter and piano-roll feedback as supported by your layout. The bundled codec and reference cover protocol **1.8**. [Protocol reference](https://github.com/ha1dcre/run4-ctl/blob/sdk-v0.2.1/docs/PROTOCOL.md)

## Development and licences

[Build and test instructions for 0.9.4](https://github.com/ha1dcre/run4-ctl/blob/v0.9.4/README.md) · [iOS installer source](https://github.com/ha1dcre/run4-ctl/tree/v0.9.4/tools/ios) · [Credits and third-party notices](NOTICE)

The FM-1 firmware is GPL-3.0. The standalone SDK, wire protocol, and codec are [MIT-licensed](https://github.com/ha1dcre/run4-ctl/blob/sdk-v0.2.1/LICENSE-MIT). The iOS installer source is MPL-2.0. The [RUN4 FIELD adapter](controllers/op1-field/) has its own [MIT licence](controllers/op1-field/LICENSE) and [build instructions](controllers/op1-field/BUILD.md). See [NOTICE](NOTICE) for project credits and component licences.

RUN4 CTL is an independent project built on [fm1-base](https://github.com/charlesvestal/fm1-base). M-VAVE is the maker of the FM-1. For your own device or firmware, use your own name and describe its compatibility as **RUN4 CTL protocol support**.
