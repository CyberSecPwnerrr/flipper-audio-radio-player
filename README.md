# Audio Radio Player v2.1

Plays WAV/MP3 from a Flipper Zero SD card on the speaker, or transmits it as FM-like audio
through the internal radio or an external CC1101. Built for Momentum mntm-012 (API 87.1).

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
2. **Select Frequency**: Manual, Preset (EU, North America, Rest of world) or Saved
   (8 slots; hold OK to delete). A preset is not permission to transmit: check your region and licence.
   PMR446 and FRS presets are left out because those need certified radios.
   In Manual, Left/Right picks a digit, Up/Down changes it (10 Hz finest).
3. **Audio Preview**: plays on the speaker.
4. **Transmit**: check the file and frequency, then press OK.
5. **Settings**: Radio (Auto, External, Internal), voice filter, gain, Find module.
6. **Credits**: authors and license.

| Button on play screen | Action |
|---|---|
| OK | Start / pause / resume |
| Hold OK | Sound: Flat / Voice / Bass |
| Up / Down | Gain 1-8 (2 is normal) |
| Hold Up / Down | Speed 50-200% in 25% steps (pitch changes too) |
| Left / Right | Tune -/+ 1 kHz (Transmit only) |
| Back | Stop; press again to leave |

On the main menu, **hold Back** to close the app.

Preview changes are heard after up to 1 second because audio is buffered. So is the filter on air.

**Best audio:** mono, 8 kHz, 16-bit PCM WAV. With ffmpeg:

    ffmpeg -i input.mp3 -ac 1 -ar 8000 -c:a pcm_s16le output.wav

## Time and transmit timer
The play screen shows the position in the file. TX timer (Settings: Off, 30, 60, 120 s; default 60)
stops transmission after that much on-air time. Pauses do not count.

## Saved settings and busy stop
File, frequency, radio, filter, gain, speed and busy level are saved on exit, or with Settings > Save settings.

Busy stop (default -80 dBm) listens before transmitting and about every half second while sending.
When it hears a signal it pauses, checks about every 0.1 s, and resumes by itself after about 0.3 s of quiet.
OK while waiting keeps it paused. The radio cannot listen while sending, so detection is not instant
and very short or weak signals can be missed. -90 is most sensitive; use -70 if it pauses for no reason.

## Sounds, bass and looks
Select Sound: Recent files (your last 5, one press to reuse), a WAV/MP3 file, or Text to Morse (700 Hz; speed control changes the pace).
Sound: Voice cuts bass, Flat keeps it, Bass boosts it. The Flipper speaker and most handhelds
cannot reproduce deep bass. Auto volume evens out quiet and loud parts.
Look: Radio (animated waves, crossed out when busy), Waveform or Minimal.

## Listen (scanner)
Receive only. Choose Walkie channels (LPD433, PMR446, FRS/GMRS), 70 cm (430-440 MHz),
Region bands (every 25 kHz step of the EU, North America or Rest of world bands) or Custom range
(From, To and a 6.25-100 kHz step; wide ranges take much longer). Then talk on your handheld nearby. When a strong signal is found: Left skips it for 5 s, Right saves it
to Saved (8 slots), OK uses it, Back stops. It shows frequency and strength only and plays no audio.
It checks only the steps you choose, and a very close handheld may be reported one channel off.
Use it to find your own radio; listening in on others is restricted in some countries, including Germany.

## Settings tabs and menu styles
Settings has four tabs: Audio, Radio, Look and System. Left/Right changes tab, Up/Down picks a row,
OK changes it. Menu style (Look tab): List, Compact, Custom, Large, Small or Carousel.
Custom adds icon, highlight and info bar options.

## Extras (v2.4)
Repeat (on air only while a TX timer is set), start delay, screen always on, vibrate alerts,
reset settings, free RAM display, and on Select Sound press Right for a 1 kHz test tone (speaker).

## New in v2.5
Hold Left/Right while playing to skip 10 s (long backward skips can take a moment).
Settings > Audio > Play folder plays the folder in name order (on air only while a TX timer is set).
Select Sound > Text to Morse > Saved Morse keeps your last 5 messages; hold OK to delete.
The file screen warns about formats that may not play well. Listen > Signal meter shows live strength.
Settings > HUD: Standard, Clean, Big or Custom play screen.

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

## Changes from fmtx (December 2026)
Modified version of https://github.com/yo3gnd/fmtx, released under GPL-3.0.
`fmtx_rf.c/.h`: module power-up retries, error codes, larger audio buffer. `dsp.c/.h`: unchanged.
`icon.png`: new. New UI, WAV/MP3 decoder and speaker preview.
