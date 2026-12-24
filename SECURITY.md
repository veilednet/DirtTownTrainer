# Security

Found something that could harm players? Report it privately with
[Report a vulnerability](https://github.com/veilednet/DirtTownTrainer/security/advisories/new). Dont open a public issue.
Say which version, what can happen and how to repeat it.

Only the latest release gets fixes.

## Is my download real

Real downloads are only on the [releases page](https://github.com/veilednet/DirtTownTrainer/releases) and
[Nexus](https://www.nexusmods.com/dirttown/mods/66). GitHub shows a SHA-256 next to each release file. Compare it with

```powershell
Get-FileHash .\file.zip
```

Releases after 1.7.3 are built by GitHub from the code in this repo, not on somebody's PC
([release.yml](.github/workflows/release.yml)). GitHub signs a public proof that says which commit a file was built from.
To check it yourself, with the [GitHub CLI](https://cli.github.com), for the zip or for the `dt_trainer.dll` in your game folder:

```powershell
gh attestation verify .\dt_trainer.dll --repo veilednet/DirtTownTrainer
```

The same source gives the same DLL, so you can also build it yourself and compare, if you use the same compiler version.
All proofs are listed on the [attestations page](https://github.com/veilednet/DirtTownTrainer/attestations). The proof says where a
file comes from. It doesnt say the code has no bugs, and it doesnt stop antivirus programs from flagging it.

The trainer zip also holds the models of the shop's cut machines. They are the game's own, so they are not in this repo:
the build copies them unchanged from release 1.7.3 and checks that file's hash first (`tools/release_zip.py`).

Antivirus programs sometimes flag it because it is an unsigned DLL that hooks into the game. If the hash matches, the
file is the one from this page. If it doesnt match, delete it and report where you got it.
