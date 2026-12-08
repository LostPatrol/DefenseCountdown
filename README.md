<!-- Describe the client HUD behavior, release installation, and source build. -->
# Defense Countdown

Defense Countdown adds an estimate in seconds immediately after the stock progress title for Salvage Operation's Uplink and Fuel Cells and the Deep Dive Black Box. It uses the title's live game font. When the zone is empty and progress drains, the label shows `FAIL` and the estimated time before failure or Black Box reset in red. Estimates update from the ordinary replicated progress and defender count using the stock speed calculation.

![Defense Countdown cover with a red arrow pointing to the 75-second HUD timer](media/defense-countdown-cover.png)

Import the mod ZIP into a DRG loader that supports local `InitCave` Blueprints, such as MINT. If upgrading, replace the previous package in the loader so only one countdown runs. Enable Defense Countdown on each client that wants to see the label. The host can run the base game.

Build with Unreal Engine 4.27.2, its Windows C++ toolchain, and PowerShell 7.4 or newer by running [scripts/Build-Pak.ps1](scripts/Build-Pak.ps1). The optional `-PreviewFixture` switch builds a separate screenshot fixture outside the installable archive.

The mod source is available under the [MIT License](LICENSE).
