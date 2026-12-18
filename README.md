# slsteam-moon

Community-maintained fork of
[swwayps/slsteam-moon](https://github.com/swwayps/slsteam-moon) carrying the
December 2026 Steam Linux client compatibility fix (updated x86_64 pattern
locators and model-validated catalog support).

It is itself a fork of [SLSsteam](https://github.com/AceSLS/SLSsteam) with extra
protocol handlers, SteamStub support, and a Lua manifest importer.

For the recommended installation method, see
[anmol210202/luatools-moon](https://github.com/anmol210202/luatools-moon).
For building, see [`docs/BUILDING.md`](docs/BUILDING.md).

> **Dec 2026 fix:** updates the required `CUser::CheckAppOwnership` and
> `CUser::PostCallback` patterns, fixes the drifted optional locators and
> decoder offsets, and accepts signed target-only `model-validated` entries
> from the published `steam-monitor` catalogs. `NotifyLicensesUpdated` and
> `MarkAppChange` stay unresolved because they need StringXref resolution that
> this branch does not implement; those optional features degrade safely.

## Credits

Upstream:

- [AceSLS](https://github.com/AceSLS) and contributors —
  the hook framework, protobuf plumbing, ownership patches,
  family-share bypass, and the broader feature set this branch
  builds on.

Reference material:

- [SteamDatabase / SteamAppInfo](https://github.com/SteamDatabase/SteamAppInfo)
  — `appinfo.vdf` v41 format documentation.
- [atom0s / Steamless](https://github.com/atom0s/Steamless) —
  invoked by the wrapper-integration helper.
- [Midrags / SFF / LumaCore](https://github.com/Midrags/SFF) —
  Windows reference port for the `LoadPackage` patch logic.
- [OpenSteamTool](https://github.com/OpenSteam001/OpenSteamTool) —
  some features were ported from or inspired by this project.
  Full credit to its author.

## Support

Open an issue in this fork:
https://github.com/anmol210202/slsteam-moon/issues

Upstream project: https://github.com/swwayps/slsteam-moon
