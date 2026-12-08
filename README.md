<!-- Describe the client HUD behavior, release installation, and source build. -->
# Salvage Countdown

Salvage Countdown adds an estimate in seconds immediately after the stock Uplink and Fuel Cells progress titles in Deep Rock Galactic. It uses the title's live game font. When the zone is empty and progress drains, the label shows `FAIL` and the estimated time before failure in red. Estimates update from the ordinary replicated progress and defender count using the stock speed calculation.

![Salvage Countdown cover with a red arrow pointing to the 75-second HUD timer](media/salvage-countdown-cover.jpg)

Download the release ZIP and import it into a DRG loader that supports local `InitCave` Blueprints, such as MINT. Enable it on each client that wants to see the label. The Pak references the HUD and font assets installed with Deep Rock Galactic.

Build with Unreal Engine 4.27.2, its Windows C++ toolchain, and PowerShell 7.4 or newer by running [scripts/Build-Pak.ps1](scripts/Build-Pak.ps1). The optional `-PreviewFixture` switch builds a separate screenshot fixture outside the installable archive.

The mod source is available under the [MIT License](LICENSE).
