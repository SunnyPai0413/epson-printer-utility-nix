# Changelog

## 1.1.0 — 2026-12-14

USB device lifecycle and confirmed CUPS print transport release; Git Tag: `v1.1.0`.
Upstream remains Epson Printer Utility 1.1.3 / epson-backend 1.3.1, and JSON schema remains 2.

- Route CUPS `ecblp` print jobs through a length-framed local UNIX socket
  (`/run/epson-printer-utility/print.sock`) served by `ecbd`, confirming per-chunk
  `ECBT_Write` delivery and `ECBT_CloseChannel` completion before reporting success.
  `ecblp0` FIFO remains in place for native maintenance commands and CUPS URI compatibility.
- Return `CUPS_BACKEND_RETRY` (6) with `STATE: +connecting-to-device` when `ecbd`
  or USB is unavailable before transfer starts, and `CUPS_BACKEND_HOLD` (3) without
  silent completion or replay if USB write, disconnect, or channel close fails mid-job.
- Terminate `ecbd` immediately on `LIBUSB_ERROR_NO_DEVICE` so the kernel releases
  stale USB file descriptors and interface claims immediately.
- Bind `ecbd.service` in the NixOS module to udev `/dev/epson_printer`
  (`dev-epson_printer.device`) by default, overriding `configure-printer@.service`
  on matching Epson USB printers, cleaning up `print.sock` on stop, and removing
  `ecbd.service` from `cups.service` and `epson-nozzle-check.service` `wants` so
  offline boots remain non-blocking.
- Replace the FIFO-only backend test with `cups-usb-transport` using real `ecblp`,
  production `print-session.h`, and fault-injection `ecbd-fixture`.
- **Upgrade note**: hosts upgrading with a USB printer already plugged in should
  replug the printer or replay the udev `add` event (`udevadm control --reload && udevadm trigger --action=add --subsystem-match=usb --attr-match=idVendor=04b8 && udevadm settle`).

## 1.0.0 — 2026-11-26

First formal public release; Git Tag: `v1.0.0`. NixOS-first packaging and
integration, with Nix packages also usable on other Linux distributions; no
native installer or service integration is supplied for those distributions.

Upstream remains Epson Printer Utility 1.1.3 / epson-backend 1.3.1.

- Restore native network discovery and connections, independently of ecbd/USB.
- Share USB status/error/warning mappings, actual ink lists and native feed counters between GUI and CLI.
- Add `devices` and `paper-count`; preserve the four existing CLI commands.
- JSON schema 2: variable ink lists, distinct black variants, independent warnings and communication outcome; see docs/JSON.md.
- Build/install native ecblp; optional NixOS CUPS integration with shared FIFO paths and locks.
- Let ecblp wait through sustained FIFO backpressure, retaining cancellation and no replay on failure; log I/O stages, errno and poll events.
- Restore CUPS backend FIFO/lock access persistently with tmpfiles ACLs, including after reboot.
- Run GUI maintenance waits in a worker; retain one-command, fail-closed scheduled maintenance.
- Add public installation, source/license and validation documentation.
- Mark every adapted upstream source file with a dated modification notice and install its generated file list.
- Validate L805 remote IPP multi-page PDF printing through NixOS CUPS and the USB
  backend on 2026-11-26; reboot checks passed for ACLs, CUPS and print jobs.
- Document Windows Epson driver access through a separate CUPS IPP RAW queue,
  coexisting with the normal ESC/P-R queue and reusing ecblp/ecbd and shared locks;
  explain RAW deprecation and the CUPS 3 migration limit.
- Record maintainer-confirmed L805 Windows Epson driver high-quality A4 photo-paper
  printing, nozzle check and Power Ink Flushing on 2026-11-26. Flushing is supplied
  by the Windows driver, not this project's maintenance API. Actual ink-placement
  DPI, CD/DVD printing and Windows bidirectional status remain unverified.
- Complete native x86_64-linux/aarch64-linux CI builds and Cachix publishing for
  the pre-release baseline; the final versioned Tag still needs its own CI runs.
- Document fixed-Tag installation, L805 driver/queue setup and optional IPP
  sharing. Other Epson models and native network maintenance remain unverified;
  successful builds do not imply hardware compatibility.

This release consolidates the internal 0.2.0 draft. JSON schema 2 differs from
the local predecessor; project version 1.0.0 does not change the upstream versions
or the JSON schema number. See the [validation context](.agents/VALIDATION.md)
for release background, dated evidence and remaining limits.
Documentation supplements retain version 1.0.0 and existing Git Tags. User guides
are consolidated under docs/; architecture, adaptation, decisions, development
and validation context are indexed by AGENTS.md under .agents/. Program code,
NixOS modules, tests and build settings are unchanged.

## 0.1.0 (local predecessor)

USB L805 maintenance adaptation using the same upstream sources, GUI, four-command CLI and optional nozzle timer.
