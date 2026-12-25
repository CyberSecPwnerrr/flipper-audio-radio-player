<div align="center">

# Audio Radio Player

**v1.5 · Flipper Zero · Momentum mntm-012 (API 87.1)**

Play WAV and MP3 audio from your Flipper Zero SD card through the speaker, or experiment with Sub-GHz audio transmission using the internal radio or an external CC1101 module.

[![GitHub stars](https://img.shields.io/github/stars/Cybersecpwnerrr/flipper-audio-radio-player?style=for-the-badge&logo=github&color=181717)](https://github.com/Cybersecpwnerrr/flipper-audio-radio-player/stargazers)
[![GitHub forks](https://img.shields.io/github/forks/Cybersecpwnerrr/flipper-audio-radio-player?style=for-the-badge&logo=github&color=181717)](https://github.com/Cybersecpwnerrr/flipper-audio-radio-player/network/members)
[![Latest release](https://img.shields.io/github/v/release/Cybersecpwnerrr/flipper-audio-radio-player?style=for-the-badge&logo=github&color=blue)](https://github.com/Cybersecpwnerrr/flipper-audio-radio-player/releases)
[![Release downloads](https://img.shields.io/github/downloads/Cybersecpwnerrr/flipper-audio-radio-player/total?style=for-the-badge&logo=github&color=blue)](https://github.com/Cybersecpwnerrr/flipper-audio-radio-player/releases)
[![Last commit](https://img.shields.io/github/last-commit/Cybersecpwnerrr/flipper-audio-radio-player?style=for-the-badge&logo=git&color=informational)](https://github.com/Cybersecpwnerrr/flipper-audio-radio-player/commits)
[![License: GPL-3.0](https://img.shields.io/badge/License-GPL--3.0-blue?style=for-the-badge)](LICENSE)

[**▶ Watch the demo**](https://cybersecpwnerrr.github.io/flipper-audio-radio-player/) · [Installation](#installation) · [Usage](#usage) · [External-CC1101](#external-cc1101) · [Legal & compliance](#legal-disclaimer)

</div>

---

> [!WARNING]
> **Radio transmission and legal compliance**
>
> Audio Radio Player enables experimental Sub-GHz audio transmission. Radio regulations differ between countries and depend on frequency, output power, bandwidth, modulation, duty cycle, antenna characteristics and equipment conformity.
>
> **A frequency appearing in this application, or being unlocked by firmware, does not mean that transmitting on it is legal.**
>
> This software does not provide regulatory approval, certify radio equipment or guarantee that a particular transmission complies with local laws.
>
> You are responsible for ensuring that your transmissions comply with all applicable regulations and that you have any required authorization. Do not use this software to bypass regional restrictions, interfere with other radio services or transmit without the required authorization.
>
> See [LEGAL.md](LEGAL.md) for further information.

## Contents

- [Overview](#overview)
- [Demo](#demo)
- [Installation](#installation)
- [Build from source](#build-from-source)
- [Usage](#usage)
- [Recommended audio format](#recommended-audio-format)
- [External CC1101](#external-cc1101)
- [Regions and firmware-unlocked bands](#regions-and-firmware-unlocked-bands)
- [Walkie-talkies and frequencies](#walkie-talkies-and-frequencies)
- [Legal disclaimer](#legal-disclaimer)
- [Compliance and verification](#compliance-and-verification)
- [Limitations](#limitations)
- [Credits and license](#credits-and-license)
- [Changes from fmtx](#changes-from-fmtx)

## Overview

Audio Radio Player plays WAV and MP3 files stored on a Flipper Zero SD card. Audio can be previewed through the device speaker or transmitted experimentally as FM-like audio through the internal radio or an external CC1101 module.

| | |
|---|---|
| **Device** | Flipper Zero |
| **Firmware** | Momentum `mntm-012` |
| **API** | 87.1 |
| **Audio formats** | WAV / MP3 |
| **Radio options** | Auto, External, Internal |

## Demo

**Tested on my own hardware!**

[▶ See the demo](https://cybersecpwnerrr.github.io/flipper-audio-radio-player/)

## Installation

1. Copy `dist/audio_radio_player.fap` to `SD:/apps/Sub-GHz/`.
2. On the Flipper Zero, open **Apps → Sub-GHz**.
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
2. **Select Frequency** — Left/Right picks a digit; Up/Down changes it (10 Hz finest).
3. **Audio Preview** — plays through the speaker.
4. **Transmit** — check the file and frequency, then press OK.
5. **Settings** — configure Radio (Auto, External, Internal), voice filter, gain, and Find module.
6. **Credits** — view authors and license.

### Playback controls

| Button on play screen | Action |
|:---|:---|
| **OK** | Start / stop |
| **Hold OK** | Voice filter on/off |
| **Up / Down** | Gain 1–8 (2 is normal) |
| **Left / Right** | Tune −/+ 1 kHz (Transmit only) |
| **Back** | Stop and return |

Preview changes are heard after up to 1 second because audio is buffered. The same applies to the filter on air.

## Recommended audio format

**Best audio:** mono, 8 kHz, 16-bit PCM WAV.

Convert an input file with `ffmpeg`:

```bash
ffmpeg -i input.mp3 -ac 1 -ar 8000 -c:a pcm_s16le output.wav
```

## External CC1101

### Pin connections

| Signal | Flipper Zero pin |
|:---|:---:|
| MOSI | 2 |
| MISO | 3 |
| CSN | 4 |
| SCK | 5 |
| GDO0 | 6 |
| GND | 8 |

Power a bare 3.3 V module from pin 9.

> [!IMPORTANT]
> The app also turns on 5 V (pin 1) in **Auto**, **External** and **Find module** modes. Use this only if your module has a regulator.

**Radio selection behavior:** Auto tries External first, then Internal.

External modules, antennas and modifications may change RF output characteristics and regulatory compliance. The user must verify the complete hardware configuration before transmitting.

## Regions and firmware-unlocked bands

**Reference:** [Official Flipper Zero Sub-GHz frequency table](https://docs.flipper.net/zero/sub-ghz/frequencies)  
**Table checked:** December 2026

> [!CAUTION]
> The following table describes firmware-unlocked transmit bands. It is **not** a list of legally authorized transmission frequencies or a guarantee of compliance with national radio regulations.

| Region | Firmware-unlocked transmit bands (MHz) |
|:---|:---|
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

**A firmware-unlocked frequency is not permission to transmit.** The applicable national regulations and technical requirements must always be checked independently.

## Walkie-talkies and frequencies

The table below describes tuning compatibility only. It does not establish that transmission is authorized.

| Radio type | Frequency (MHz) | Works with this app? |
|:---|:---|:---|
| LPD433 (69 channels) | `433.075–434.775`, 25 kHz steps. Channel n = `433.075 + (n-1) × 0.025` | Yes, where the 433 band is unlocked |
| 70 cm amateur / dual-band handheld | About `430–440` (US `420–450`) | Only the unlocked part; a licence is needed to use amateur privileges |
| PMR446 (Europe) | `446.00625–446.19375`, 12.5 kHz steps | No in the EU region: transmit is blocked |
| FRS / GMRS (USA) | `462.5625–467.7125` | No in the US region: blocked |
| MURS (USA) | `151–154` | No: the CC1101 cannot tune there |
| 2 m amateur | `144–148` | No: the CC1101 cannot tune there |
| CB | About `27` | No: the CC1101 cannot tune there |

### Common LPD433 channels

| Channel | Frequency (MHz) |
|:---:|---:|
| 1 | `433.075` |
| 18 | `433.500` |
| 35 | `433.925` |
| 69 | `434.775` |

Use narrow FM with CTCSS/DCS off. The CC1101 tunes in steps of about 397 Hz.

> [!WARNING]
> **Compatibility does not imply authorization.** Being able to tune to or receive a radio service does not mean that transmitting on that service is permitted. Some radio services require specific certified equipment, channel restrictions or individual authorization.

## Legal disclaimer

This is an experimental tool, provided without warranty. It is not a certified radio transmitter, regulatory approval or legal advice.

**Users are responsible for their own transmissions and for ensuring that their use of the software and connected hardware complies with applicable laws.**

- A frequency unlocked by firmware is not a licence or authorization to transmit.
- Firmware region checks are a technical safeguard, not a complete legal-compliance assessment.
- Do not modify the application or firmware to circumvent regional transmission restrictions.
- Power, duty cycle, bandwidth, modulation, antenna characteristics and equipment conformity requirements still apply.
- The signal may be wider and less clean than a certified radio's and may cause interference.
- External CC1101 modules and antennas may have different RF characteristics from the internal radio.
- **Germany:** check the current Bundesnetzagentur frequency allocations and conditions before transmitting. Amateur radio operation requires the appropriate authorization and compliance with amateur-radio operating rules, including identification and restrictions on transmitted content.
- **USA:** the 433 MHz unlicensed rules generally do not allow voice transmission.
- Never transmit on emergency, aviation, police or other protected radio-service frequencies.
- Respect copyright in the audio you play.

**No guarantee of legal immunity:** Nothing in this repository, its documentation or its license guarantees that a user or developer is exempt from legal responsibility. A disclaimer does not replace statutory obligations or regulatory approval.

The developers do not authorize unlawful transmissions, intentional interference or circumvention of applicable radio restrictions.

## Compliance and verification

Before using RF transmission in a particular country or with a particular hardware configuration, users should independently verify:

- The applicable frequency allocation and permitted application.
- The transmitter's actual output power and resulting ERP/EIRP.
- Occupied bandwidth and modulation characteristics.
- Duty-cycle and channel-access requirements.
- Antenna gain, cable losses and other RF characteristics.
- Applicable equipment conformity and certification requirements.

The project does not claim that these parameters have been independently measured, certified or approved for every supported hardware configuration.

For regulatory questions, consult the relevant national telecommunications authority or a qualified radio-compliance specialist.

## Limitations

- Audio is 8 kHz; over the air it sounds rough.
- High-rate stereo MP3s may stutter. Convert them as shown in [Recommended audio format](#recommended-audio-format).
- Settings are not saved when the app closes.

## Credits and license

Created by **Cybersecpwnerrr**.

- Inspired by and reusing code from [yo3gnd/fmtx](https://github.com/yo3gnd/fmtx).
- MP3 decoding by **minimp3** ([lieff](https://github.com/lieff)).

Released under **GPL-3.0**. See [`LICENSE`](LICENSE).

## Changes from fmtx

**December 2026** · Modified version of [yo3gnd/fmtx](https://github.com/yo3gnd/fmtx), released under GPL-3.0.

| File(s) | Changes |
|:---|:---|
| `fmtx_rf.c` / `fmtx_rf.h` | Module power-up retries, error codes, larger audio buffer |
| `dsp.c` / `dsp.h` | Unchanged |
| `icon.png` | Unchanged |
| New components | New UI, WAV/MP3 decoder and speaker preview |

---

<div align="center">

**If this project is useful to you, consider giving the repository a ⭐.**

[⭐ Star this repository](https://github.com/Cybersecpwnerrr/flipper-audio-radio-player)

</div>
