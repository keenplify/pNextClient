# Online installer

`CounterStrike-pNextClient-Setup.exe` is a small Inno Setup wizard for players. It asks for a folder, downloads the stock `steam_legacy` Counter-Strike 1.6 files and the latest release of this fork into it, and creates a `Counter Strike` shortcut on the desktop and in the Start menu. It is the only installer a release carries. Upstream's offline installer (`installer/`, `tools/installer/`), which holds one NextClient build and copies the game from the player's Steam folder, stays in the tree but is no longer published.

The shortcut starts `NextClientPlay.exe`. Each time, it asks GitHub for the fork's latest release; when the installed one is older and the game is not running, it downloads the release, checks it against the hashes in `NextClient-<tag>.release.json`, replaces the release files and then starts the game. Existing `*.cfg` files and `setting_guard.ini` are kept, except under `platform/defaults`. When GitHub cannot be reached or a release has no files yet, the game starts as installed. `config.cfg` is never written, replaced or removed.

The wizard also offers to install the 1.6 Competitive launcher, selected by default. The option is shown only when 1.6 Competitive is not already installed for this user or computer; setup then downloads its newest installer and runs it silently. A failed download or install of it does not stop the game setup. Uninstalling pNextClient does not remove 1.6 Competitive.

Uninstalling removes the files the installer downloaded and leaves everything else in the folder: settings, custom maps, demos.

The game files come from the 1.6 Competitive download servers; their path and SHA-256 are constants in `src/main.rs`, next to the server list. The installer itself does not change per release, because it always fetches the latest one.

The Release workflow builds it and attaches it to each release, which keeps `releases/latest/download/CounterStrike-pNextClient-Setup.exe` working. Build it locally with `tools/setup/build.ps1`. The installer is not signed, so Windows SmartScreen warns on first run.
