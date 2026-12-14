# Dawn Run: Mac playtest

## Play

Download the packaged game from the release Assets, not the automatic Source code ZIP. Follow the release notes if the download is split and open `DawnRun.app`. This playtest targets Apple silicon; Intel Macs are not supported by this binary. Unreal Editor and Xcode are not needed to play.

On the same local network, choose a hero and **Host a Run** from one Mac. On the other, choose **Join by IP** and enter the host Mac's local IP address. Join before starting the run. Internet matchmaking and cross-platform hosting are not verified for this release. The optional AI service is not required for the game’s fallback behavior.

Unless the release says otherwise, the build is a non-notarized playtest and macOS may block it through Gatekeeper. Do not disable Gatekeeper. Verify where the download came from and compare the SHA-256 published with the release before opening.

## Rebuild

Use Unreal Engine 5.8 and its supported Xcode toolchain. Clone with Git LFS installed and fetch the LFS files; keep the Unreal project content alongside `DawnRun.uproject`. From the project directory, adjust the Unreal installation path if needed:

```sh
UE='/Users/Shared/Epic Games/UE_5.8'
OUT="$HOME/Desktop/DawnRun-Mac-Staging"
"$UE/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun \
  -project="$PWD/DawnRun.uproject" -platform=Mac -clientconfig=Development \
  -build -cook -stage -pak -package -archive -archivedirectory="$OUT" \
  -unattended -utf8output
```

Use Developer ID signing and Apple notarization before wider distribution. Keep the ZIP out of Git history and upload it as a release asset. Don’t add `.env`, local credentials, raw asset downloads, caches, or build logs.

Credits for the menu render: Soldier Full Tactical Gear by 1799danly (CC BY, rendered into the menu artwork); S.W.A.T. Operator - Remastered by jeandiz (Sketchfab Standard, rendered into the menu artwork); concrete by Poly Haven (CC0). The downloadable playtest is a cooked game, not a source asset pack.
