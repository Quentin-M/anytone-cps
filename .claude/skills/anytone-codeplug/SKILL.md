---
name: anytone-codeplug
description: Build and upload an AnyTone D878UVII (FW 4.00) codeplug headlessly with anytone-cli - channels, zones, scan lists, startup zone/channel - from a JSON spec (e.g. RepeaterBook results plus static GMRS/simplex channels). Use when asked to generate, change or write a D878 codeplug without the GUI.
---

# Programmatic D878UVII codeplug

Tools in this repo: `cli/anytone_cli.cpp` (binary `anytone-cli`) and `tools/make_codeplug_csv.py`.
Only the **AT-D878UVII, firmware 4.00** (radio reports `ID878UV2`/`V101`) is supported; the CLI refuses anything else.

## Build the CLI (once)
```
cmake -B build -DANYTONE_BUILD_CLI=ON && cmake --build build --target anytone-cli
```
Needs Qt 6 (Core, Gui, Widgets, SerialPort, Multimedia; the desktop target is configured too). The top-level
CMakeLists reads `QT_GCC_DIR` (Qt prefix) on Linux. Run with `QT_QPA_PLATFORM=offscreen` on a headless box.
Serial port: `/dev/ttyACM0` (user must be in `dialout`).

## Workflow (always in this order)
1. **Backup + baseline**: `anytone-cli read /dev/ttyACM0 backup-$(date +%F).atd`. Keep this file. It carries every
   setting, talkgroup, radio ID and contact-independent data of the radio, so the final write changes only what you
   rebuild. Never write a codeplug that was not derived from a `read` of the same radio unless the user accepts that
   all settings revert to defaults (`anytone-cli new` makes such a default file; use it for dry runs only).
2. **Spec**: write `spec.json` (format in the header of `tools/make_codeplug_csv.py`). Sources: RepeaterBook export
   converted by you into the spec (output freq -> `rx`, input freq -> `tx`, PL -> `tone_tx`; FM -> `mode: fm`,
   DMR -> `mode: dmr` with `cc`, `slot`, `tg`), plus static channels (GMRS 1-22, MURS, NOAA WX rx-only, 2 m/70 cm
   simplex calling frequencies). For DMR channels `tg` must be a talkgroup already in the radio (check
   `<Talkgroup` entries of the backup) and `radio_id` the *name* of a Radio ID entry.
3. **CSVs**: `python3 tools/make_codeplug_csv.py spec.json out/` -> `channels.csv zones.csv scanlists.csv`.
4. **Build**:
   ```
   anytone-cli build backup.atd new.atd --clear-channels \
     --channels out/channels.csv --zones out/zones.csv --scanlists out/scanlists.csv \
     --startup-zone-a "LOCAL FM" --startup-channel-a "W2ABC NYC" \
     --startup-zone-b "GMRS" --startup-channel-b "GMRS 1"
   ```
   `--clear-channels` wipes channels and zones first; scan lists are always replaced when `--scanlists` is given.
   Other flags: `--mem-zone-a/-b`, `--priority-zone-a/-b`. Talkgroups can be imported with `--talkgroups f.csv`.
5. **Dry run**: `anytone-cli dryrun new.atd [--dump image.bin]` encodes into an in-memory radio image, decodes it
   back and compares channel/zone counts. It must print `OK`. Also inspect the printed per-zone channel counts.
6. **Show the user** the summary (channels, zones, scan lists, startup channels) and get explicit confirmation.
7. **Write**: `anytone-cli write /dev/ttyACM0 new.atd --yes`. This writes radio data only (channels, zones, scan
   lists, settings, IDs, ...), **not** the digital contact database or images. Never interrupt it; the radio shows
   PC WRITE until the session ends. If it hangs, power-cycle the radio and re-run.

## Why names, not slot numbers
Zones, scan lists and startup channels are stored on the radio as raw indices, so inserting a channel shifts
everything. The CSV flow identifies channels by (name, RX, TX) and resolves indices at build time; startup/priority
zones and channels are given by name. Regenerate everything from the spec instead of editing slots.

## Known quirks (found by reading the code)
- The stock channel CSV importer keeps the "Scan List" and "Receive Group List" columns as names but never links them;
  `anytone-cli build` resolves them itself (`0xff` = none). Imports through the GUI do not.
- The channel edit dialog in the GUI sets the scan list pointer but not the stored index, so choosing a scan list there
  may not reach the radio. Prefer the CLI for scan lists. (Not fixed in the GUI yet.)
- Startup channel is the position *inside the chosen startup zone*; zones must be contiguous (no empty slot between
  named zones) so zone index == position shown in the GUI. The CSV zone numbering 1..N guarantees this.
- New scan lists copy timing (look-back, dropout, dwell) from the first non-empty scan list of the baseline.
- Fresh channels get defaults for everything not in the CSV (no DTMF/2-tone/5-tone IDs, no APRS, no encryption).
- Prefabricated SMS and digital contacts are not touched by `write`. Use `contacts-tool` (tests/) for contacts.
- Frequencies must be inside the radio's bands (VHF 136-174, UHF 400-520, 220 MHz 220-225 MHz).
- Do not write single blocks or partial regions; the D878UVII erases the surrounding flash block.
