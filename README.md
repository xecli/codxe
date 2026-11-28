# CoD Xe

**CoD Xe** is an open-source modding environment for the **Xbox 360** versions of older Call of Duty games.

It supports both physical Xbox 360 consoles and emulation via Xenia Canary.

WHY? This started as a fun side project to run a CodJumper mod on older Call of Duty games, then grew into a more generic modding environment for the games.

The name comes from Call of Duty and **Xe**non.

> [!NOTE]
> **This is a fork.** [xecli/codxe](https://github.com/xecli/codxe) adds **Modern Warfare 3 (IW5, TU24)
> multiplayer** support to [CoD Xe](https://github.com/michaeloliverx/codxe) by michaeloliverx: custom maps in a
> **CUSTOM MAPS** menu row, mod folders with rawfile, string table, image, script and fastfile overrides, support
> for Global Thermonuclear War (the mode itself is in the Starter Pack), and a log file for problem reports. See
> [docs/iw5.md](docs/iw5.md).
>
> - Release: **CodXe IW5 v0.1.0-beta.1** (pre-release, tag `iw5-v0.1.0-beta.1`). The IW5 work is console-tested;
>   the other games are built from the same source but were not console-tested for this release.
> - Custom maps are built with the IW5 Xbox support in [xecli/OpenAssetTools](https://github.com/xecli/OpenAssetTools).
> - Report problems on this fork's issue page with the release tag and the build string from `codxe.log`, not
>   upstream.

## Requirements

To run CoD Xe, you will need one of the following:

- Xbox 360 capable of running unsigned code (JTAG/RGH/DEVKIT/Bad Update)
- [Xenia Canary - Xbox 360 Emulator](https://github.com/xenia-canary/xenia-canary)

> [!IMPORTANT]
> This guide requires **Xenia Canary**. Plugin support is not available in Xenia master builds.

## Installation

Download the latest release zip (for IW5, `codxe-iw5-v0.1.0-beta.1.zip`) from the [releases page](https://github.com/xecli/codxe/releases) and follow [docs/install.md](docs/install.md).

## Supported Games

| Game                                 | Title Update | Singleplayer | Multiplayer | Supported Region                                |
| ------------------------------------ | ------------ | ------------ | ----------- | ----------------------------------------------- |
| Call of Duty 2 (IW2)                 | TU3          | Yes          | Yes         | `Call of Duty 2 (USA, Europe)`                  |
| Call of Duty 3 (NGL)                 | TU3          | No           | Yes         | `Call of Duty 3 (USA, Europe)`                  |
| Call of Duty 4: Modern Warfare (IW3) | TU4          | Yes          | Yes         | `Call of Duty 4 - Modern Warfare (USA, Europe)` |
| 007: Quantum of Solace               | TU2          | Yes          | Yes         | `007 - Quantum of Solace (USA, Europe) (En,Fr)` |
| Call of Duty: World at War (T4)      | TU7          | Yes          | Yes         | `Call of Duty - World at War (USA, Europe)`     |
| Call of Duty: Modern Warfare 2 (IW4) | TU9          | Yes          | Yes         | `Call of Duty - Modern Warfare 2 (USA, Europe)` |
| Call of Duty: Modern Warfare 2 (IW4) | TU6          | No           | Yes         | `Call of Duty - Modern Warfare 2 (USA, Europe)` |
| Call of Duty: Black Ops (T5)         | TU11         | Yes          | Yes         | `Call of Duty - Black Ops (USA, Europe)`        |
| Call of Duty: Modern Warfare 3 (IW5) | TU24         | No           | Yes         | `Call of Duty - Modern Warfare 3 (USA Europe)`  |

See [Installing title updates](docs/title-updates.md) for title update installation instructions.

Feature support varies by game and mode. See the game-specific docs below for more.

## Documentation

- [Installation](docs/install.md)
- [Installing title updates](docs/title-updates.md)
- [Feature overview](docs/features.md)
- [Usermap metadata](docs/usermaps.md)
- [Call of Duty 2 (IW2)](docs/iw2.md)
- [Call of Duty 4: Modern Warfare (IW3)](docs/iw3.md)
- [Call of Duty: World at War (T4)](docs/t4.md)
- [Call of Duty: Modern Warfare 2 (IW4)](docs/iw4.md)
- [Call of Duty: Modern Warfare 3 (IW5)](docs/iw5.md)
- [007: Quantum of Solace](docs/qos.md)

## Included Mods

Several supported games ship with a ready-to-use `codjumper` mod in this repo:

- [`resources/iw3/_codxe/mods/codjumper`](resources/iw3/_codxe/mods/codjumper)
- [`resources/iw4/_codxe/mods/codjumper`](resources/iw4/_codxe/mods/codjumper)
- [`resources/iw5/_codxe/mods/codjumper`](resources/iw5/_codxe/mods/codjumper)
- [`resources/t4/_codxe/mods/codjumper`](resources/t4/_codxe/mods/codjumper)

These mods are practical examples of the `_codxe` mod layout and a starting point.
The IW5 release zip carries no mods; its optional mods and maps come in a separate Starter Pack zip.

Several games also include an `example` mod that demonstrates the GSC loader with small, focused scripts:

- [`resources/iw2/_codxe/mods/example`](resources/iw2/_codxe/mods/example)
- [`resources/iw3/_codxe/mods/example`](resources/iw3/_codxe/mods/example)
- [`resources/iw4/_codxe/mods/example`](resources/iw4/_codxe/mods/example)
- [`resources/qos/_codxe/mods/example`](resources/qos/_codxe/mods/example)
- [`resources/t4/_codxe/mods/example`](resources/t4/_codxe/mods/example)
- [`resources/t5/_codxe/mods/example`](resources/t5/_codxe/mods/example)

## Xenia Canary Setup

Enable plugins and game-relative writes in `xenia.config.toml`:

```toml
allow_plugins = true
allow_game_relative_writes = true
```

Game-specific Xenia plugin configs and patches live under [`resources/xenia`](resources/xenia).

## Building

### Requirements

- Visual Studio 2010 Ultimate Edition
- Xbox 360 SDK

### Build

Initialize submodules:

```powershell
git submodule update --init --recursive
```

Open `codxe.sln` and build `Release|Xbox 360` or `Debug|Xbox 360`.

Or run:

```powershell
make build
```

## Credits

In some way or another, this project would not have been possible without the following people and projects:

- [callofduty4x](https://github.com/callofduty4x)
- [IW4x](https://github.com/iw4x)
- [kej](https://github.com/kejjjjj)
- [ClementDreptin](https://github.com/ClementDreptin/ModdingResources)
- [cOz and xkelib contributors](https://github.com/cOzInABox/xkelib)

IW5 support in this fork: XeCLI, on top of CoD Xe by [michaeloliverx](https://github.com/michaeloliverx/codxe).
IW5 custom maps are built with [OpenAssetTools](https://github.com/Laupetin/OpenAssetTools) by Laupetin.
