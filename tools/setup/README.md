# Online installer

`CounterStrike-pNextClient-Setup.exe` is a small Inno Setup wizard for players. It asks for a folder, downloads the stock `steam_legacy` Counter-Strike 1.6 files and the latest release of this fork into it, and creates a `Counter Strike` shortcut on the desktop and in the Start menu. It differs from the release's `NextClient-<tag>-setup.exe`, which carries one NextClient build and copies the game from the player's Steam folder.

The shortcut starts `NextClientPlay.exe`. Each time, it asks GitHub for the fork's latest release; when the installed one is older and the game is not running, it downloads the release, checks it against the hashes in `NextClient-<tag>.release.json`, replaces the release files and then starts the game. Existing `*.cfg` files and `setting_guard.ini` are kept, except under `platform/defaults`. When GitHub cannot be reached or a release has no files yet, the game starts as installed. `config.cfg` is never written, replaced or removed.

Uninstalling removes the files the installer downloaded and leaves everything else in the folder: settings, custom maps, demos.

The game files come from the 1.6 Competitive download servers; their path and SHA-256 are constants in `src/main.rs`, next to the server list. The installer itself does not change per release, because it always fetches the latest one.

Build with `tools/setup/build.ps1`. The installer is not signed, so Windows SmartScreen warns on first run.
