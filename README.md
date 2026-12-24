# Audio Radio Player v1.5

Plays WAV/MP3 from a Flipper Zero SD card on the speaker, or transmits it as FM-like audio
through the internal radio or an external CC1101. Built for Momentum mntm-012 (API 87.1).

> [!WARNING]
> **Radio transmission and legal compliance**
>
> Audio Radio Player enables experimental Sub-GHz audio transmission. Radio regulations differ between countries and depend on frequency, output power, bandwidth, duty cycle, antenna characteristics and equipment conformity.
>
> A frequency appearing in this application does not mean that transmitting on it is legal.
>
> You are responsible for ensuring that your transmissions comply with local regulations. Do not use this software to bypass regional restrictions or transmit without the required authorization.
>
> See [LEGAL.md](LEGAL.md) for further information.

## Credits and license
By **Cybersecpwnerrr**. Inspired by and reusing code from
[yo3gnd/fmtx](https://github.com/yo3gnd/fmtx). MP3 decoding by minimp3 (lieff).
GPL-3.0, see `LICENSE`.

## Install
Copy `dist/audio_radio_player.fap` to `SD:/apps/Sub-GHz/`. Open Apps > Sub-GHz.

## Build
    pip install ufbt
    ufbt update --hw-target=f7 --local=flipper-z-f7-sdk-mntm-012.zip
    ufbt
The SDK zip is on the Momentum-Firmware releases page.

## Use
The main screen shows the selected file and frequency.

1. **Select Audio File**: choose a file, then press OK to confirm.
2. **Select Frequency**: Left/Right picks a digit, Up/Down changes it (10 Hz finest).
3. **Audio Preview**: plays on the speaker.
4. **Transmit**: check the file and frequency, then press OK.
5. **Settings**: Radio (Auto, External, Internal), voice filter, gain, Find module.
6. **Credits**: authors and license.

| Button on play screen | Action |
|---|---|
| OK | Start / stop |
| Hold OK | Voice filter on/off |
| Up / Down | Gain 1-8 (2 is normal) |
| Left / Right | Tune -/+ 1 kHz (Transmit only) |
| Back | Stop and return |

Preview changes are heard after up to 1 second because audio is buffered. So is the filter on air.

**Best audio:** mono, 8 kHz, 16-bit PCM WAV. With ffmpeg:

    ffmpeg -i input.mp3 -ac 1 -ar 8000 -c:a pcm_s16le output.wav

## External CC1101
MOSI=pin 2, MISO=3, CSN=4, SCK=5, GDO0=6, GND=8. Power a bare 3.3 V module from pin 9.
The app also turns on 5 V (pin 1) in Auto, External and Find module: use it only if your module
has a regulator. Auto tries External first, then Internal.

## Regions (official Flipper firmware table, checked December 2026)
Source: https://docs.flipper.net/zero/sub-ghz/frequencies

| Region | Unlocked transmit bands (MHz) |
|---|---|
| EU (incl. Germany), UK, Switzerland, Norway, Turkey, Russia, Ukraine | 433.05-434.79, 868.15-868.55 |
| USA, Canada, Australia, New Zealand, much of Latin America | 304.10-321.95, 433.05-434.79, 915-928 |
| UAE | 420-440 |
| Taiwan | 304.50-321.95, 433.075-434.775, 915-927.95 |
| Singapore | 300-300.30, 312-316, 433.50-434.79, 444.40-444.80 |
| Israel, India | 433.05-434.79 |
| Philippines | 430-440 |
| China | 314-316, 430-432, 433.05-434.79 |
| Rest of world | 312-315.25, 920.50-923.50 |

The source lists more countries. Frequencies outside your bands are blocked ("not working").
Your device's provisioned region and Momentum's check decide; the app shows the result on the
frequency screen.

## Walkie-talkies and frequencies
| Radio type | MHz | Works with this app? |
|---|---|---|
| LPD433 (69 channels) | 433.075-434.775, 25 kHz steps. Channel n = 433.075 + (n-1) x 0.025 | Yes where the 433 band is unlocked |
| 70 cm amateur / dual-band handheld | about 430-440 (US 420-450) | Only the unlocked part; a licence is needed to use amateur privileges |
| PMR446 (Europe) | 446.00625-446.19375, 12.5 kHz steps | No in the EU region: transmit is blocked |
| FRS / GMRS (USA) | 462.5625-467.7125 | No in the US region: blocked |
| MURS (USA) | 151-154 | No: the CC1101 cannot tune there |
| 2 m amateur | 144-148 | No: the CC1101 cannot tune there |
| CB | about 27 | No: the CC1101 cannot tune there |

Common LPD433 channels: 1 = 433.075, 18 = 433.500, 35 = 433.925, 69 = 434.775.
Use narrow FM with CTCSS/DCS off. The CC1101 tunes in steps of about 397 Hz.

## Legal disclaimer
This is an experimental tool, provided without warranty. **You are responsible for every
transmission.** This is not legal advice.
- A frequency unlocked by firmware is not a licence. Limits on power, duty cycle, bandwidth,
  voice or music and equipment approval still apply.
- The signal is wider and less clean than a certified radio's and may cause interference.
- Germany: check current Bundesnetzagentur rules for short-range devices, or hold an amateur
  licence and follow amateur rules (including identification and no music broadcasting).
- USA: the 433 MHz unlicensed rules generally do not allow voice transmission.
- Never transmit on emergency, aviation, police or other services' frequencies.
- Respect copyright in the audio you play.

## Limitations
- Audio is 8 kHz; over the air it sounds rough.
- High-rate stereo MP3s may stutter. Convert them as shown above.
- Settings are not saved when the app closes.

## Changes from fmtx (December 2026)
Modified version of https://github.com/yo3gnd/fmtx, released under GPL-3.0.
`fmtx_rf.c/.h`: module power-up retries, error codes, larger audio buffer. `dsp.c/.h` and
`icon.png`: unchanged. New UI, WAV/MP3 decoder and speaker preview.
