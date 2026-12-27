# Audio Radio Player v2.2

<div align="center">

Plays WAV/MP3 from a Flipper Zero SD card on the speaker, or transmits it as FM-like audio through the internal radio or an external CC1101. Built for Momentum mntm-012 (API 87.1).

[![GitHub stars](https://img.shields.io/github/stars/CyberSecPwnerrr/flipper-audio-radio-player?style=for-the-badge&logo=github&color=181717)](https://github.com/CyberSecPwnerrr/flipper-audio-radio-player/stargazers)
[![GitHub forks](https://img.shields.io/github/forks/CyberSecPwnerrr/flipper-audio-radio-player?style=for-the-badge&logo=github&color=181717)](https://github.com/CyberSecPwnerrr/flipper-audio-radio-player/network/members)
[![Latest release](https://img.shields.io/github/v/release/CyberSecPwnerrr/flipper-audio-radio-player?style=for-the-badge&logo=github&color=blue)](https://github.com/CyberSecPwnerrr/flipper-audio-radio-player/releases)
[![Release downloads](https://img.shields.io/github/downloads/CyberSecPwnerrr/flipper-audio-radio-player/total?style=for-the-badge&logo=github&color=blue)](https://github.com/CyberSecPwnerrr/flipper-audio-radio-player/releases)
[![Last commit](https://img.shields.io/github/last-commit/CyberSecPwnerrr/flipper-audio-radio-player?style=for-the-badge&logo=git&color=informational)](https://github.com/CyberSecPwnerrr/flipper-audio-radio-player/commits)
[![License: GPL-3.0](https://img.shields.io/badge/License-GPL--3.0-blue?style=for-the-badge)](LICENSE)

[**Watch the demo**](https://cybersecpwnerrr.github.io/flipper-audio-radio-player/demo/) · [Installation](#installation) · [Usage](#usage) · [External CC1101](#external-cc1101) · [Legal disclaimer](#legal-disclaimer)

</div>

---

> [!WARNING]
> **Radio transmission and legal compliance**
>
> This is an experimental tool, not a certified radio transmitter. A frequency unlocked by firmware is not a licence or authorization to transmit.
>
> Transmission legality depends on your country, frequency, power, duty cycle, bandwidth, modulation, antenna, equipment conformity and transmitted content.
>
> Never transmit on emergency, aviation, police or other protected radio-service frequencies.
>
> See [LEGAL.md](LEGAL.md) for further information.

## Contents

- [Overview](#overview)
- [New in v2.2](#new-in-v22)
- [Demo](#demo)
- [Installation](#installation)
- [Build from source](#build-from-source)
- [Usage](#usage)
- [Recommended audio format](#recommended-audio-format)
- [Time and transmit timer](#time-and-transmit-timer)
- [Saved settings and busy stop](#saved-settings-and-busy-stop)
- [Sounds, bass and looks](#sounds-bass-and-looks)
- [Listen (scanner)](#listen-scanner)
- [External CC1101](#external-cc1101)
- [Regions and firmware-unlocked bands](#regions-and-firmware-unlocked-bands)
- [Walkie-talkies and frequencies](#walkie-talkies-and-frequencies)
- [Legal disclaimer](#legal-disclaimer)
- [Limitations](#limitations)
- [Credits and license](#credits-and-license)
- [Changes from fmtx](#changes-from-fmtx)

## Menu

<div align="center">
  <img src="demo/menu.gif" alt="Audio Radio Player Menu" width="300">
</div>

## Overview

Audio Radio Player plays WAV and MP3 files stored on a Flipper Zero SD card. Audio can be previewed through the device speaker or transmitted experimentally as FM-like audio through the internal radio or an external CC1101 module.

Version 2.2 includes the Version 2.1 features below, plus playback skipping, folder playback, saved Morse messages, additional playback HUD layouts, a signal meter, a 1 kHz speaker test tone and additional system settings and extras.

| | |
|---|---|
| **Device** | Flipper Zero |
| **Firmware** | Momentum `mntm-012` |
| **API** | 87.1 |
| **Audio formats** | WAV / MP3 |
| **Radio options** | Auto, External, Internal |

## New in v2.2

Version 2.2 adds the following features:

- **10-second playback skip** — jump through audio during playback.
- **Play folder** — play audio from a selected folder.
- **Saved Morse messages** — keep Morse text messages for quick reuse.
- **Playback HUD layouts** — choose from additional playback display styles.
- **Signal meter** — view a signal-strength indication.
- **1 kHz speaker test tone** — test the device speaker.
- **Additional system settings and extras** — expanded app configuration and utility options.

## Demo

**Tested on my own hardware!**

[See the demo](https://cybersecpwnerrr.github.io/flipper-audio-radio-player/demo)

## Installation

1. Copy `dist/audio_radio_player.fap` to `SD:/apps/Sub-GHz/`.
2. On the Flipper Zero, open **Apps > Sub-GHz**.
3. Launch **Audio Radio Player**.

## Build from source

Install `ufbt`, update the SDK for the target firmware, and build:

```bash
pip install ufbt
ufbt update --hw-target=f7 --local=flipper-z-f7-sdk-mntm-012.zip
ufbt
```

The SDK zip is available on the [Momentum-Firmware releases page](https://github.com/Next-Flip/Momentum-Firmware/releases).

## Usage

The main screen shows the selected file and frequency.

1. **Select Audio File** — choose a file, then press OK to confirm.
2. **Select Frequency** — Manual, Preset (EU, North America, Rest of world) or Saved (8 slots; hold OK to delete). A preset is not permission to transmit: check your region and licence. PMR446 and FRS presets are left out because those need certified radios. In Manual, Left/Right picks a digit, Up/Down changes it (10 Hz finest).
3. **Audio Preview** — plays through the speaker.
4. **Transmit** — check the file and frequency, then press OK.
5. **Settings** — configure Radio (Auto, External, Internal), sound filter, gain, volume behavior, busy level and Find module. Settings can also be saved manually.
6. **Credits** — view authors and license.

### Playback controls

| Button on play screen | Action |
|---|---|
| OK | Start / pause / resume |
| Hold OK | Cycle Sound: Flat / Voice / Bass |
| Up / Down | Gain 1-8 (2 is normal) |
| Hold Up / Down | Speed 50-200% in 25% steps (pitch changes too) |
| Left / Right | Tune -/+ 1 kHz (Transmit only) |
| Back | Stop; press again to leave |

On the main menu, **hold Back** to close the app.

Preview changes are heard after up to 1 second because audio is buffered. So is the filter on air.

## Recommended audio format

**Best audio:** mono, 8 kHz, 16-bit PCM WAV.

Convert an input file with `ffmpeg`:

```bash
ffmpeg -i input.mp3 -ac 1 -ar 8000 -c:a pcm_s16le output.wav
```

OR
Use My Website https://cybersecpwnerrr.github.io/flipper-audio-radio-player/demo/AudioConverter.html

## Time and transmit timer

The play screen shows the position in the file.

TX timer (Settings: Off, 30, 60, 120 s; default 60) stops transmission after that much on-air time. Pauses do not count.

## Saved settings and busy stop

File, frequency, radio, filter, gain, speed and busy level are saved on exit, or with Settings > Save settings.

Busy stop (default -80 dBm) listens before transmitting and about every half second while sending.

When it hears a signal it pauses, checks about every 0.1 s, and resumes by itself after about 0.3 s of quiet.

OK while waiting keeps it paused.

The radio cannot listen while sending, so detection is not instant and very short or weak signals can be missed. -90 is most sensitive; use -70 if it pauses for no reason.

## Sounds, bass and looks

The sound selection menu provides three options:

- **Recent files** — quickly access your last 5 audio files. Select one to reuse it without browsing again.
- **Audio file** — select a WAV or MP3 file from the SD card.
- **Text to Morse** — convert text into Morse code audio at 700 Hz. The speed control also changes the Morse playback pace.

### Sound modes

Three sound profiles are available:

| Mode | Description |
|---|---|
| **Voice** | Cuts bass for clearer voice playback. |
| **Flat** | Keeps the original sound balance. |
| **Bass** | Boosts bass frequencies. |

The Flipper speaker and most handhelds cannot reproduce deep bass.

**Auto volume** evens out quiet and loud parts to make playback more consistent.

### Visual styles

Choose between three playback screen appearances:

- **Radio** — animated radio waves, crossed out when busy.
- **Waveform** — waveform-style playback visualization.
- **Minimal** — a simple, clean playback screen.

## Listen (scanner)

**Receive only.** The Listen feature scans selected frequency ranges and helps locate nearby radio signals.

Available scan categories:

- **Walkie channels** — LPD433, PMR446 and FRS/GMRS.
- **70 cm** — 430-440 MHz.
- **Region bands** — frequency steps across the EU, North America or Rest of world bands.
- **Custom range** — choose From, To and a scan step between 6.25 and 100 kHz. Wider ranges take much longer.

When a signal is found:

| Button | Action |
|---|---|
| Left | Skip the signal for 5 seconds |
| Right | Save the frequency to Saved (8 slots) |
| OK | Use the found frequency |
| Back | Stop scanning |

The scanner displays frequency and signal strength only; it does not play received audio.

It checks only the steps you choose, and a very close handheld may be reported one channel off.

Use it to find your own radio; listening in on others is restricted in some countries, including Germany.

## External CC1101

### Pin connections

| Signal | Flipper Zero pin |
|---|---:|
| MOSI | 2 |
| MISO | 3 |
| CSN | 4 |
| SCK | 5 |
| GDO0 | 6 |
| GND | 8 |

Power a bare 3.3 V module from pin 9.

> [!IMPORTANT]
> The app also turns on 5 V (pin 1) in Auto, External and Find module modes. Use this only if your module has a regulator.

**Radio selection behavior:** Auto tries External first, then Internal.

## Regions and firmware-unlocked bands

**Reference:** [Official Flipper Zero Sub-GHz frequency table](https://docs.flipper.net/zero/sub-ghz/frequencies)

**Table checked:** December 2026

> [!CAUTION]
> The following table describes firmware-unlocked transmit bands. It is not a list of legally authorized transmission frequencies or a guarantee of compliance with national radio regulations.

| Region | Unlocked transmit bands (MHz) |
|---|---|
| EU (incl. Germany), UK, Switzerland, Norway, Turkey, Russia, Ukraine | `433.05–434.79`, `868.15–868.55` |
| USA, Canada, Australia, New Zealand, much of Latin America | `304.10–321.95`, `433.05–434.79`, `915–928` |
| UAE | `420–440` |
| Taiwan | `304.50–321.95`, `433.075–434.775`, `915–927.95` |
| Singapore | `300–300.30`, `312–316`, `433.50–434.79`, `444.40–444.80` |
| Israel, India | `433.05–434.79` |
| Philippines | `430–440` |
| China | `314–316`, `430–432`, `433.05–434.79` |
| Rest of world | `312–315.25`, `920.50–923.50` |

The source lists more countries. Frequencies outside your bands are blocked ("not working").

Your device's provisioned region and Momentum's check decide; the app shows the result on the frequency screen.

## Walkie-talkies and frequencies

The table below describes tuning compatibility only. It does not establish that transmission is authorized.

| Radio type | Frequency (MHz) | Works with this app? |
|---|---|---|
| LPD433 (69 channels) | `433.075–434.775`, 25 kHz steps. Channel n = `433.075 + (n-1) × 0.025` | Yes, where the 433 band is unlocked |
| 70 cm amateur / dual-band handheld | About `430–440` (US `420–450`) | Only the unlocked part; a licence is needed to use amateur privileges |
| PMR446 (Europe) | `446.00625–446.19375`, 12.5 kHz steps | No in the EU region: transmit is blocked |
| FRS / GMRS (USA) | `462.5625–467.7125` | No in the US region: blocked |
| MURS (USA) | `151–154` | No: the CC1101 cannot tune there |
| 2 m amateur | `144–148` | No: the CC1101 cannot tune there |
| CB | About `27` | No: the CC1101 cannot tune there |

### Common LPD433 channels

| Channel | Frequency (MHz) |
|---:|---:|
| 1 | `433.075` |
| 18 | `433.500` |
| 35 | `433.925` |
| 69 | `434.775` |

Use narrow FM with CTCSS/DCS off.

The CC1101 tunes in steps of about 397 Hz.

> [!WARNING]
> **Compatibility does not imply authorization.** Being able to tune to or receive a radio service does not mean that transmitting on that service is permitted. Some radio services require specific certified equipment, channel restrictions or individual authorization.

## Legal disclaimer

This is an experimental tool, provided without warranty. **You are responsible for every transmission.** This is not legal advice.

- A frequency unlocked by firmware is not a licence. Limits on power, duty cycle, bandwidth, voice or music and equipment approval still apply.
- The signal is wider and less clean than a certified radio's and may cause interference.
- Germany: check current Bundesnetzagentur rules for short-range devices, or hold an amateur licence and follow amateur rules (including identification and no music broadcasting).
- USA: the 433 MHz unlicensed rules generally do not allow voice transmission.
- Never transmit on emergency, aviation, police or other services' frequencies.
- Respect copyright in the audio you play.

For regulatory questions, consult the relevant national telecommunications authority.

## Limitations

- Audio is 8 kHz; over the air it sounds rough.
- High-rate stereo MP3s may stutter. Convert them as shown in [Recommended audio format](#recommended-audio-format).

## Credits and license

Created by **Cybersecpwnerrr**.

- Inspired by and reusing code from [yo3gnd/fmtx](https://github.com/yo3gnd/fmtx).
- MP3 decoding by **minimp3** ([lieff](https://github.com/lieff)).

Released under **GPL-3.0**. See [`LICENSE`](LICENSE).

## Changes from fmtx

**December 2026** · Modified version of [yo3gnd/fmtx](https://github.com/yo3gnd/fmtx), released under GPL-3.0.

| File(s) | Changes |
|---|---|
| `fmtx_rf.c` / `fmtx_rf.h` | Module power-up retries, error codes, larger audio buffer |
| `dsp.c` / `dsp.h` | Unchanged |
| `icon.png` | New |
| New components | New UI, WAV/MP3 decoder and speaker preview |

## Version 2.2 changelog

- Added 10-second playback skipping.
- Added folder playback.
- Added saved Morse messages.
- Added more playback HUD layouts.
- Added a signal meter.
- Added a 1 kHz speaker test tone.
- Added additional system settings and extras.

---

<div align="center">

**If this project is useful to you, consider giving the repository a star.**

[Star this repository](https://github.com/CyberSecPwnerrr/flipper-audio-radio-player)

</div>
