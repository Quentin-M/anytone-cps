<p align="center">
  <img src="desktop/icons/d878_icon.png" />
</p>

# anytone-cps

An open-source, cross-platform Customer Programming Software (CPS) for the AnyTone 878UVII series radios, written in c++.

This project aims to provide a modern, scriptable, and community-maintained alternative to the stock AnyTone CPS, while keeping the workflow familiar for existing users.

Currently, this project is in Alpha stage and is a work is progress. Make sure you have a backup of your codeplug in the event that you need to factory reset your radio. Not all functionality has been added but will be updated as soon as features become available. Currently, only FW version 4.00 is supported.

> **Note**  
> This project is not affiliated with, endorsed by, or supported by AnyTone / Qixiang. All trademarks are the property of their respective owners.

---

## Headless codeplug building (`anytone-cli`)
`cli/anytone_cli.cpp` builds and uploads a codeplug without the GUI (`-DANYTONE_BUILD_CLI=ON`):
`read` the radio to an `.atd`, `build` channels/zones/scan lists from CSVs (matched by name + frequency, never by
slot) with startup zones/channels set by name, `dryrun` the encode/decode round trip, then `write`.
`tools/make_codeplug_csv.py` turns a JSON channel spec into those CSVs. See `.claude/skills/anytone-codeplug/SKILL.md`.

## Developer tools
Headless checks (not part of the default build, `-DANYTONE_BUILD_TESTS=ON`):
- `list-order-test <codeplug.atd>|synthetic` sorts/moves every list and checks that the object graph is unchanged in memory, after the write encoder + read decoder, and after saving and loading `.atd`.
- `xml-roundtrip-test [seeds]` fills an in-memory radio image with random data, reads it, saves it to `.atd` XML, loads it again and compares what would be written to the radio.
- `contacts-tool dry|write|verify` writes the contact database from a codeplug file to an in-memory image or to the radio (contact regions only) and verifies it byte by byte.
- `serial-peek <port> <hex-address>...` reads 16-byte blocks from the radio (PROGRAM, read and END only, nothing is written).

> Never write single 16-byte blocks to the radio to change one setting: the D878UVII erases the surrounding flash block when the session ends. Always write complete regions, as the CPS does.

---

## Version number
The version is written in one place, the file `VERSION` (`MAJOR.MINOR.PATCH`). CMake reads it, the
application shows it in the About window next to the changelog, and the build stops if the first
release heading of [CHANGELOG.md](CHANGELOG.md) carries a different number. A new feature visible to
the user raises the minor number, every fix raises the patch number.

## Supported Devices
- D878UVII

## Why?
The stock CPS for the 878UVII:

- Is Windows-only and does not run using WINE
- Makes bulk edits and codeplug management harder than it needs to be
- Slow Performance

## Planned Updates
- Repeater Book Import
- Get all functionality working and verified (possibly except firmware update — only one radio is
  available for testing, unless someone donates one :))

# Reporting Bugs & Requesting Features

- **Bugs**: Please include:
    - OS and version
    - Radio model and firmware version
    - Description of what you were doing
    - Error output / stack trace
- **Feature requests**: Explain:
    - What problem you’re trying to solve
    - How you currently work around it (if at all)
    - Any reference code / examples that might help

---

# Feature Parity
Compared against the official AnyTone D878UVII CPS (v4.00, screenshots of every menu entry and dialog) and the code in this repository.

Legend: **R/W** = read from and write to the radio implemented; **R** = read only; **File** = editable and saved in the `.atd` codeplug file only, no radio transfer; **-** = not implemented. R/W means the code path exists; it has not necessarily been verified on every firmware.

## Common Setting
| Official CPS item | anytone-cps | Radio | Notes |
| - | :---: | :---: | - |
| Channel | Yes | R/W | List + full edit dialog (all fields visible in the official dialog: APRS, digital, encryption, 5Tone/2Tone/DTMF, scrambler). Copy/cut/paste, sort and reorder |
| Zone | Yes | R/W | A/B channel, hide flag, member editor (add/remove, Up/Down) |
| Scan List | Yes | R/W | Priority channels, look-back, dropout, dwell |
| Roaming Channel | Yes | R/W | |
| Roaming Zone | Yes | R/W | |
| FM | Yes | R/W | |
| Auto Repeater Offset Frequencies | Yes | R/W | |
| Device Information | Yes | R | Model, bands and version |
| Optional Setting | Yes | R/W | All 17 tabs: Power-on, Alert Tone, Alert Tone1, Display, GPS/Ranging, VFO Scan, Auto repeater, Record, Volume/Audio, Work Mode, Vox/BT, STE, FM, Power Save, Key Function, Other, Digital Func |
| Alarm Setting (Emergency Information) | Yes | R/W | Analog alarm, digital alarm, work alone, man down |
| Local Information | Yes | R | Read-only; editing is under Tool -> Expert Options |
| Hot Key | Yes | R/W | Analog Quick Call, State Information, Hot Key tabs |
| APRS | Yes | R/W | Digital + analog channels, 8 fix positions, receive filters, report flags |
| GPS Roaming | Yes | R/W | |

## Digital
| Official CPS item | anytone-cps | Radio | Notes |
| - | :---: | :---: | - |
| Master ID | Yes | R/W | |
| Radio ID List | Yes | R/W | |
| Contact/Talk Group | Yes | R/W | |
| Prefabricated SMS | Yes | R | Writing is disabled: the radio does not show templates written with the known layout |
| Receive Group Call List | Yes | R/W | |
| Encryption Code | Yes | R/W | |
| AES Encryption Code | Yes | R/W | |
| ARC4 Encryption Code | Yes | R/W | |
| Digital Contact List (1-500,000) | Yes | R/W | 25 pages of 20,000 contacts |
| Friends List | - | - | Menu entry hidden; the official dialog (search by DMR ID/name/call sign, add/delete members) is not implemented |
| Talk Alias Settings | Yes | R/W | |

## Analog
| Official CPS item | anytone-cps | Radio | Notes |
| - | :---: | :---: | - |
| Analog Address Book | Yes | R/W | |
| 5Tone Setting | Yes | R/W | Decode, encode, information codes, PTT ID BOT/EOT, special call |
| 2Tone Setting | Yes | R/W | Encode and decode tabs |
| DTMF Setting | Yes | R/W | M1-M16, PTT ID, remote kill/stun, special call |

## Menus and tools
| Official CPS item | anytone-cps | Notes |
| - | :---: | - |
| File: New / Open / Save / Save As | Yes | Codeplug stored as `.atd` (XML); the official `.rdt` format is not read or written |
| Model / Model Information / Set Com | Yes | |
| Read from / Write to radio | Yes | Selectable regions: radio data, digital contacts, boot image, standby pictures |
| Import / Export | Yes | CSV lists; channel, zone and talk group imports, przemienniki.net repeater lists |
| Boot Image, Standby BK Picture 1/2 | Yes | R/W |
| Default Channel Information | Yes | |
| Expert Options (AT_OPTIONS) | Yes | R/W of the 0x100 local information block |
| Firmware and Icon Updates | - | Menu entry present but disabled |
| APRS Information Manager | - | Menu entry present but disabled |
| View menu, toolbar read/write shortcuts | - | |
| Per-row sort/move of lists | Extra | Not in the official CPS: sort by column and move to top/up/down/bottom with all references remapped |

Other differences:
- Additional channel fields exist in anytone-cps (Compand, QDC 1200, custom scrambler, DMR CRC ignore, TX interrupt) that are not visible in the official channel dialog screenshot.
- Only FW 4.00 (radio reports `ID878UV2` / `V101`) is supported. D890UV (FW 1.03) pages (AM Air, AM Zone, Repeater Whitelist, Satellite) exist in the code but are outside this comparison.

---

# Donations
As this project take a quite a bit of time as well as costs to purchase new radios to be able to support them, donations are appreciated but not required.
You can send money via paypal to k7dmg@protonmail.com.

# Troubleshooting

## Serial Device Not Accessible
If you are having issues where the  COM port cannot be opened, you may need to add yourself to the dialout user group.

    sudo usermod -a -G dialout <username>

After running the command, logout then back in and the serial ports should now be accessible.


# License
anytone-cps - A multi-platform CPS for Anytone radios.

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License along with this program; if not, write to the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
