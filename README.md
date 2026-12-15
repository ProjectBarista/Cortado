<img src="src/resource/cortado.svg" width="88" alt="Cortado">

# Cortado

[![Build check](https://github.com/ProjectBarista/Cortado/actions/workflows/build_check.yml/badge.svg)](https://github.com/ProjectBarista/Cortado/actions/workflows/build_check.yml)
[Releases](https://github.com/ProjectBarista/Cortado/releases) · [Build instructions](BUILD.md) · [Barista](https://github.com/ProjectBarista/Barista)

Cortado is an independent fork of [Cemu](https://github.com/cemu-project/Cemu) for Windows and Linux. It connects a physical Wii U GamePad through [libbarista](https://github.com/ProjectBarista/libbarista) for second-screen video, audio, controls, touch, motion and NFC. Barista handles the wireless connection using a compatible standard Wi-Fi adapter.

## Get started

1. Choose a **Cortado** download from [GitHub Releases](https://github.com/ProjectBarista/Cortado/releases) or [build from source](BUILD.md). Earlier Cemu-branded downloads use the old update channel. Install the first Cortado build manually.
2. Pair the GamePad in [Barista](https://github.com/ProjectBarista/Barista) and start **Screen + controller**.
3. Open **Options → General settings → Barista** in Cortado. Follow the [controller and NFC setup](BUILD.md#barista-gamepad-support) to finish pairing the controls.

The Windows installer uses its own application directory. Portable profiles stay alongside the executable. If there is no Cortado profile, a pre-existing Cemu profile can be used in place, so back up your settings before switching between builds.

## Updates and platforms

**Upgrading from Cortado 3.0** — Install the first [ProjectBarista release](https://github.com/ProjectBarista/Cortado/releases) manually. Version 3.0 only accepts downloads from its original GitHub owner. Back up your settings and saves and keep your existing portable profile in place.

Windows x64 and Linux x86-64 AppImage release builds can install updates from this repository. Cortado checks the version, platform and SHA-256 digest from GitHub before installation. Linux archive builds link to the matching release for manual installation. Development builds link to the release list. macOS builds are paused until Barista supports macOS.

## Development

`main` is the Cortado release branch. [`upstream`](https://github.com/ProjectBarista/Cortado/tree/upstream) holds an unmodified snapshot of official Cemu. See the [maintainer notes](CONTRIBUTING.md#bringing-in-cemu-fixes) for how to refresh it and cherry-pick a fix.

Cortado retains compatibility with [Cemu community graphic packs](https://github.com/cemu-project/cemu_graphic_packs) and the [Cemu compatibility wiki](https://wiki.cemu.info/). Please direct Cortado-specific feedback to this project.

## Credits and licenses

Cortado builds on the work of Team Cemu and the [Cemu contributors](https://github.com/cemu-project/Cemu/graphs/contributors). ProjectBarista maintains this fork independently.

The Cemu-derived emulator files remain under the [Mozilla Public License 2.0](LICENSE.txt) except where their headers specify different terms. Dependencies have their own licenses, including [libbarista's GPL-2.0-only terms and notices](https://github.com/ProjectBarista/libbarista/blob/14084f9/NOTICE.md). Consult the corresponding source and notices for your build.
