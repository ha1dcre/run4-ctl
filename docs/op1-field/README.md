# RUN4 FIELD for OP-1 Field

[All RUN4 controllers](../../README.md#controllers)

RUN4 FIELD turns the OP-1 Field into a USB-MIDI controller for RUN4 on iPhone or iPad. The app supplies pages, parameter values, and transport status. Control them with the four encoders, function buttons, and keyboard. The screenshots show the OP-1 Field emulator running with RUN4 test data.

![RUN4 FIELD showing a Tape waveform, loop, levels, and four parameter slots](images/tape.png)

## Install through Open Field

You need an OP-1 Field on OS **1.7.3** with **Open Field** installed, a USB data cable, and RUN4 with controller support on iPhone or iPad. RUN4 FIELD was tested in the emulator with **Open Field 0.31 / Base 49** and display profile **1.7**. For a first-time Open Field installation, follow the project guide. [Open Field guide](https://github.com/LaP0573/open-field/blob/main/docs/guide.md)

1. Download [RUN4 FIELD](https://github.com/ha1dcre/run4-ctl/releases/download/op1-field/RUN4-FIELD.zip) and extract `RUN4 FIELD.pack`.
2. Turn on the OP-1 Field normally and connect it to your computer with a USB data cable.
3. In Chrome, open the installer. Click **Connect**, then use **+** to add `RUN4 FIELD.pack`. [Open Field installer](https://lap0573.github.io/open-field/)
4. Send the changes, confirm with **T1** on the OP-1 Field, and wait for it to restart. The installer replaces any previous RUN4 FIELD pack.

## Connect to RUN4

1. Connect the OP-1 Field to the iPhone or iPad with a USB data cable and open RUN4. The OP-1 Field must be connected as a USB-MIDI device.
2. Press **Shift + Drop** on the OP-1 Field. The controller may show `PAIRING` while it connects. Once connected, `USB` appears in the transport row.
3. Press **Shift + Drop** to return to the OP-1 Field interface. Press **Metronome** to resync with RUN4.

![RUN4 FIELD Help showing the open and exit shortcut, encoders, and USB resync](images/help-start.png)

## Pages and parameters

**K1–K4** correspond to the four encoders from left to right. Turn the matching encoder to change a value. Hold **Shift** to make finer adjustments.

| On the OP-1 Field | In RUN4 |
| --- | --- |
| **T1 / T2 / T3 / T4** | Home / ENV / LFO / FX |
| **Shift + T1 / T2 / T3 / T4** | Edit / GLO / ARP / SEQ |
| **Press and turn Blue** | Change focus |
| **Press and turn Ochre** | Change track |
| **Press and turn Gray** | Change subpage |
| **Press T1 twice** | Open the workspace browser |
| **Press T2–T4 twice** | Open the parameter list for that page group |
| **Turn an encoder in a list** | Browse items. Click **Blue** to select or press **Drop** to close |

The current workspace determines which parameters and subpages are available.

![RUN4 workspace browser](images/workspaces.png)

## Playing, transport, and recording

- The **keyboard** plays the current RUN4 track. **Octave − / +** changes the octave. Hold **Shift** to change tracks with those buttons.
- **Play / Stop** controls the transport in the current RUN4 view.
- **Rec / Shift + Rec** starts recording or overdubbing in views that support it.
- **Lift** undoes the last RUN4 edit.
- **Tape** can show the waveform, loop, playhead, and five level meters. **Poly** and **TÓLF** show the piano roll when RUN4 opens that view.

![Piano roll on the OP-1 Field with Poly parameters](images/piano-roll.png)

## Help and troubleshooting

Press **Help** to open or close the on-device guide. Press **T1–T4** or turn **Blue** to switch between Start, Pages, Play, and Browse.

| Display or behavior | What to check |
| --- | --- |
| **CONNECT USB MIDI** or **OFFLINE** | Check the USB data cable, the connection to the iPhone or iPad, and the OP-1 Field's USB-MIDI connection |
| **WAITING FOR RUN4** or **PAIRING** | Open RUN4 and press **Metronome** on the OP-1 Field |
| **WAITING FOR PAGE** | Open a page in RUN4 or press **T1** on the OP-1 Field for Home |
| **Shift + Drop** does nothing | After restarting, check that RUN4 FIELD is listed among installed packs in the Open Field installer |
| Remove the pack | Click **Remove** next to RUN4 FIELD in the Open Field installer and confirm on the OP-1 Field |

Emulator tests cover USB-MIDI input, transport, the Tape and piano roll views, and every Help tab. USB connectivity was verified on a physical OP-1 Field with an earlier build.

## Source and licences

RUN4 FIELD is an independent Open Field pack. The Field adapter is MIT-licensed. Its download includes the compiled MIT-licensed RUN4 Controller SDK component and the original licence notices. The SDK source is available separately. [Field adapter source](../../controllers/op1-field/) · [Build instructions](../../controllers/op1-field/BUILD.md) · [Third-party notices](../../controllers/op1-field/THIRD_PARTY.md) · [SDK release](https://github.com/ha1dcre/run4-ctl/releases/tag/sdk-v0.2.1)
