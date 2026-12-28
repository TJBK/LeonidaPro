# LeonidaPro

A story-mode menu for GTA VI on a jailbroken PS5: OpenLeonidaMenu 0.4 as the base, with the features of LeonidaX in English.

- **Games:** `PPSA01547` and `PPSA38500`, versions `01.002.001` and `01.003.001`. On any other version it stops without writing to the game.
- **Send** `LeonidaPro.elf` to port 9021, before the game starts or while you play. No ps5debug needed. Use no other menu at the same time.
- **Open** with R3 + D-pad Right (can be changed in the settings), in story mode. A notification shows that the menu is running.
- **Files on the console:** `/data/leonidapro/loader.log` and `settings.ini`.
- **New versions:** a build from GitHub asks GitHub once per start for the newest version and shows a notification and a text in the game's help box when there is one. Turn it off in About.
- Rows that your game version does not support are grey.
- **License:** MIT, see `LICENSE`. By James St-Pierre (OpenLeonidaMenu); tables and native ids from LeonidaX by a0yark (MIT).

> For your own console and game, in single player only. Back up your story save first.

## Two parts

| Folder | What it is |
|---|---|
| `base/` | Loading, drawing, controls, the API, offsets and tests. A fork leaves this alone, so it can take updates without conflicts. |
| `menu/` | The menu itself: name, version, pages, features, colors, images. A fork changes anything here. |

To make your own menu, start with [base/docs/FORKING.md](base/docs/FORKING.md).

## Build

You need `clang`, `ld.lld`, `llvm-objcopy` and `llvm-nm` (LLVM), Python 3.9 or newer, and for the
payload the PS5 payload SDK in `/opt/ps5-payload-sdk` or wherever `PS5_PAYLOAD_SDK` points.

```sh
make                              # build/leonidapro.elf, with debug information
make release                      # a build to give away, in build/release/
make deploy PS5_HOST=<address>    # build it and send it to the console, port 9021
make test                         # run the tests on your computer
make check                        # everything that must pass before a commit
make help                         # the other commands
```

On macOS, put Homebrew's LLVM on the path first: `export PATH="$PATH:/opt/homebrew/opt/llvm/bin"`.
`make check` also needs `clang-format`, `clang-tidy` and `ruff`.

## More

- [FORKING.md](base/docs/FORKING.md): make your own menu, with an example, and keep it up to date
- [API.md](base/docs/API.md): what a page or feature can use
- [OFFSETS.md](base/docs/OFFSETS.md): game addresses, and supporting another game version
- [LOADER.md](base/docs/LOADER.md): how the menu gets into the game
- [RENDERING.md](base/docs/RENDERING.md): how it is drawn
- [NATIVES.md](base/docs/NATIVES.md) and [HOOKS.md](base/docs/HOOKS.md): facts about the game
