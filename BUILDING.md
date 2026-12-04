# PocketBook builds

## Dictionary downloads

`config/dictionaries.json` is the curated, checksum-pinned list used by
Settings > Dictionaries on firmware 6 builds. CMake validates it and generates
the application table; builds do not contact dictionary providers.

Entries with `format: "stardict"` point to an original StarDict ZIP archive.
Their filename is the destination folder ending in `.stardict`, and
`installed_size` reserves space for the unpacked files alongside the download.
The installer verifies the archive hash, extracts only dictionary files into a
private staging folder, validates indexes and data ranges, then renames the whole
folder into place. Existing installations are preserved. Lookup reads mapped
indexes with sparse record offsets and keeps only one decompressed dictzip chunk;
alternate forms use the `.syn` index without expanding millions of entries.
The native PocketBook format remains available in the PocketBook versions submenu for each language.
Original StarDict sources are mirrored with attribution under immutable
`/downloads/dictionaries/stardict-<version>/` URLs.

To prepare new packs, cache the StarDict source archives named
`wikdict-{source}-{target}.zip` for every direction between `en`, `ru` and `cs`,
and `reader-{language}.zip` for `en`, `ru`, `uk` and `cs`. WikDict archives come
from `https://download.wikdict.com/dictionaries/stardict/`; monolingual archives
come from `https://www.reader-dict.com/file/{language}/dict-{language}-{language}-noetym.zip`.
Use Python 3.12+ and the PyGlossary checkout pinned by `CONVERTER` in
`tools/prepare-dictionaries.py` on `PYTHONPATH`, then run:

```sh
python3 tools/prepare-dictionaries.py <cached-archives> <output> --version YYYYMMDD
```

The output contains ten native `.dic` packs, their catalogue, upstream metadata,
source checksums and attribution. Alternate word forms become searchable entries.
Articles exceeding the native record limit are shortened with a notice and counted
in `sources.json`. The data remains CC BY-SA 4.0; preserve credits and source links.
Retain the cached source archives to reproduce that version, since upstream URLs
can change. Check the packs against the firmware dictionary engine before hosting.
Publish packs, `credits.txt`, `sources.json` and `catalog.json` together under a new,
immutable `/downloads/dictionaries/<version>/` directory, then copy its catalogue
to `config/dictionaries.json`. Never overwrite a published version.

The `stardict` ARM regression checks plain/dictzip data, compressed and 64-bit
indexes, Unicode and alternate forms, multiple definitions, malformed records,
traversal/duplicate filenames, interrupted unpacking and existing-file safety.
`native-dictionary-api` exercises the production adapter against a firmware-shaped
C library: next/previous require a dictionary object and sized output buffers,
while exact lookup uses pointer outputs. It checks long articles, changing words,
end-of-list results and deferred article snapshots. The suggestion UI owns the
displayed strings so rebuilding a list cannot invalidate its input arguments.
The `dictionary-download` ARM regression covers the language menus and both formats in both orientations,
delayed Wi-Fi requests, verification and installation, existing-file preservation,
network errors, cancellation during download and verification, and a complete
StarDict ZIP download followed by an actual lookup. It uses fake
network/UI callbacks; physical-reader Wi-Fi and touch testing remain separate.

Build families are declared in `config/targets/*.json`: `pb632-fw6` retains the
Touch HD 3 configuration; `pocketbook-armv7-softfp` produces one experimental
shared package for six known models with separately pinned validation firmware. See
[device candidates and admission checks](DEVICE-SUPPORT.md) for expansion status.

```sh
python3 tools/targets.py --list
CR3_REVISION=local bash tools/docker-build-pocketbook.sh pb632-fw6
```

This selects the SDK, compiler flags, firmware runtime and package assets from
the profile. A firmware dependency/ABI check and the twenty-six ARM regressions
must pass before packaging. Reports include target identity and the complete
profile is embedded in `system/share/cr3/metadata/build-info.json`. Different profiles use separate build
directories and Docker input caches. The first profiled build recompiles objects;
the historical PB632 wrapper reuses its existing downloaded/extracted inputs.

The original PB632 commands and output names below remain supported.

Build the shared package with:

```sh
CR3_RELEASE_VERSION=1.0.8 CR3_REVISION=shared-ota bash tools/docker-build-pocketbook.sh pocketbook-armv7-softfp
```

This uses the independent `coolreader-pocketbook-armv7-softfp-work` volume and
the existing host download cache. The first setup also verifies/downloads the
four pinned candidate firmware archives (about 1.4 GB in addition to the primary
SDK/firmware inputs). Extraction caches under `work/qualification` are reused.
Before producing `dist/coolreader-pocketbook-armv7-softfp-<revision>.zip`, it runs
thirteen software probes per additional firmware, verifies eager-bound startup
and symbol availability, and binds every report to the primary regression report
and exact binary hash. Missing, failed, stale or modified runtime evidence blocks
packaging. The ZIP includes the general defaults, exact runtime registry and
firmware reports. New builds never inherit earlier physical-device validation.

Runtime profiles are generated from `config/pocketbook-devices.json`. The shared
CPU baseline is ARMv7-A/NEON/VFPv3/softfp; it does not require the Cortex-A7-specific
VFPv4 flags of the historical target. Shared OTA uses one `ota/pocketbook-armv7-softfp.txt` compatibility descriptor
and one versioned `downloads/coolreader-shared/<version>/coolreader-pocketbook-armv7-softfp.zip`
for every eligible model. Shared updates use their own staging/rollback directories;
PB632-only staged updates are ignored. Unknown model/firmware pairs are rejected
by the application. See [installation and limitations](README-pocketbook-armv7.txt).

To inspect the pinned Verse Pro, Era and InkPad 4 firmware against an existing
PB632 build, run `bash tools/docker-qualify-firmware.sh pb634 pb700 pb743g`.
See [firmware qualification](DEVICE-SUPPORT.md#reproduce-firmware-qualification-without-a-reader)
for input provenance, cache options, reports and the limits of these probes.

From the repository root:

```sh
CR3_REVISION=local bash tools/docker-build-touch-hd3.sh
```

This builds the PocketBook ARM executable, runs all twenty-six ARM/QEMU regression
groups and package checks, and writes the ZIP, SHA-256 file, test report and
separate debug symbols into `dist/`. It does not install or publish the build.

## Requirements

- Docker with `linux/amd64` containers enabled, Python 3.9+ and curl on the host.
- Internet for the first setup: approximately 1.1 GB for the pinned B288 SDK and
  PocketBook firmware, plus the Ubuntu build image and packages.
- Several GB of Docker disk space. SDK, runtime and incremental objects stay in
  the `coolreader-touch-hd3-work` Docker volume; archives stay in `work/downloads/`.

The SDK contains Linux x86-64 tools. On Apple Silicon, keep the VM ARM64 and
use Rosetta for the AMD64 build container. There is no need for an x86-64 VM.
For Colima, install Rosetta if absent and start the existing profile with:

```sh
softwareupdate --install-rosetta --agree-to-license
colima stop
colima start --arch aarch64 --vm-type vz --vz-rosetta --cpu 6 --memory 12
```

Stopping Colima interrupts its running containers; do that only when those
workloads can stop. The tested Mac configuration is ARM64/VZ, Rosetta enabled,
6 CPUs and 12 GiB RAM. The build wrapper does not restart or reconfigure Docker.

## What the wrapper does

1. Downloads the SDK and firmware from the URLs pinned in
   `tools/docker/inputs.json`, resumes incomplete transfers and verifies SHA-256.
2. Builds an Ubuntu 24.04 AMD64 image with the necessary host tools.
3. Extracts the SDK into the Linux volume, repairing only internal symlinks.
4. Extracts the firmware's ext2 and SquashFS files using userspace tools to
   obtain the ARM loader, libraries and test fonts. No privileged mounts,
   physical reader, SSH connection or Ubuntu server are needed.
5. Runs `tools/build-touch-hd3.sh` as the invoking user's UID/GID, with read-only
   source files and writable cache/output directories.

SDK/firmware archives and extracted proprietary inputs are local caches and
are excluded from Git. Nothing from your home directory or SSH configuration
is mounted into the container.

## Options and output

```sh
JOBS=2 CR3_REVISION=my-test bash tools/docker-build-touch-hd3.sh
```

`JOBS` defaults to 4. Revision names may contain letters, digits, `.`, `_` and
`-`. Repeated builds reuse the image, SDK, firmware runtime and compiled objects.
Use one build at a time per cache volume. Set `CR3_DOCKER_VOLUME` for an
independent cache or `CR3_DOCKER_IMAGE` to choose the image tag.

Artifacts:

- `dist/coolreader-touch-hd3-fw6.11.2001-<revision>.zip`
- The matching `.zip.sha256`
- `dist/coolreader-touch-hd3-<revision>.tests.json`
- `dist/coolreader-touch-hd3-<revision>.debug`

The ZIP's `system/share/cr3/metadata/build-info.json` identifies its source commit, uncommitted changes,
dependencies, executable hash and automated test evidence. A local build does
not inherit the published release's physical-device confirmation.

Install ZIPs contain only `system/` and `applications/` at their top level.
Guides and the association template are in `system/share/cr3/doc/`; GPL and
dependency notices are in `system/share/cr3/licenses/`; build metadata and
firmware qualification evidence are in `system/share/cr3/metadata/`. Keeping
support files inside system storage prevents them appearing as books in Library.

To remove only the Docker build cache, stop any build using it, then run:

```sh
docker volume rm coolreader-touch-hd3-work
```

This removes extracted inputs and object files, not the source, archives or
`dist/` artifacts. The next build prepares the volume again.

## Native Linux builds

The original script remains available for an already configured Linux x86-64
SDK environment:

```sh
export POCKETBOOK_SDK="$PWD/work/sdk/SDK-B288-6.10"
bash tools/build-touch-hd3.sh
```

`python3 tools/build-pocketbook.py --target pb632-fw6` is the target-aware native
entry point. Its default build directory is `work/build-pb632-fw6`; Docker uses
`work/build-docker-pb632-fw6`. `CR3_BUILD_DIR` can select another clean directory.
An existing directory bound to a different profile or SDK is rejected.

Tests use the existing bundled QEMU when available, otherwise `qemu-arm` on
PATH. `CR3_QEMU` selects an explicit executable. The firmware runtime and fonts
must have the layout described in `tests/README.txt`; the Docker bootstrap
prepares that layout automatically.

## Versioned OTA releases

Set `CR3_RELEASE_VERSION=1.0.0` (SemVer MAJOR.MINOR.PATCH) alongside the build
revision. Increase the version for every published package; never replace the
bytes of a published version. The engine version is tracked separately.
The initial OTA-enabled build requires one USB installation because older FW6
builds explicitly disabled OTA and their launcher cannot install staged updates.
After that, Settings → OTA Update reads the PB632/FW6 stable channel from
https://pocketbook.nimbushub.eu/ota/pb632-fw6.txt and downloads the immutable
version path. Only newer versions for PB632 firmware U632.6.11.2001 are accepted.
The package checksum and embedded release version must match before staging.
On restart, the launcher merges assets in a separate directory and switches it
into place, preserving configuration, history, last book and custom assets.
Interrupted switches recover the previous directory; a failed first application
run rolls back. Keep enough free storage for the ZIP and two copies of assets.
The installer uses the existing launcher; future launcher changes require USB.

OTA package extraction has an ARM regression for wrong checksums, path traversal,
missing binaries and wrong versions. The launcher and version comparison also
have isolated host regressions. Physical-device OTA testing is still required.

OTA UI checks also cover deferred dispatch, retained settings menus, repeated taps,
explicit OK dismissal, compatibility details and network/manifest/download failures.

OTA checks and downloads use an independent HTTPS transfer driven by UI timers.
The check presents installed/available versions before downloading, reports real
byte/percentage progress (bytes only when the length is unknown), allows cancellation,
verifies the package and offers Restart now / Later. Later installs on the next
normal application launch. Transfer cancellation removes partial downloads; HTTP,
TLS/network, checksum, archive and local storage errors stay visible until OK.
Automatic downloading is never enabled; periodic checks are described below.

Automatic update checks run 30 seconds after the application becomes visible,
then at most once per day while active. They do not invoke Wi-Fi connection
helpers, display progress or errors, or wake standby/background tasks. Failures
retry after 30 minutes. A newer version is announced on the normal reading screen
after menus/native dialogs close, using Download / Later. Later suppresses the
same version for 24 hours, including across restarts. Accepted downloads use the
normal progress, cancellation and restart flow. Settings → Check for updates
automatically disables/enables these checks; manual OTA Update remains available.

The FW6 status-line menu offers independent frontlight icon, brightness and
temperature switches. They default off. The icon follows the firmware enabled
flag; brightness shows 0% while off even if a positive setting is remembered.
Temperature is the firmware's 0–100 warmth level, not Kelvin; unavailable values
are omitted. Live checks use weak timers only while the app is visible and
refresh the reading display only when the state changes.

Compact frontlight status uses a sun/brightness image (slashed when disabled),
with rendering checks at 8, 12, 16 and 24 pixels and inverted colours. Full menu
redraws discard clean-row paint caches after native dialogs/network helpers;
OTA dismissal restores the visible menu without changing its page or selection.

## Reading performance candidate

FW6 builds prepare a neighboring page after 150 ms of inactivity following a
screen paint or handled event. They prioritize the latest reading direction
and wait another 350 ms after preparing that page before preparing the other
neighbor. The weak timer prepares at most one page per callback on the UI
thread and skips background tasks, standby, native dialogs and menus. It uses
the existing nearby-page cache.
Only an already painted single-page layout is eligible; scroll/two-page modes
and the final page are skipped. Layout, selection and settings changes retain
the engine's existing cache invalidation. Speculative work can still delay an
input that arrives while that one page is being painted; reader testing is
needed to choose the idle delay and assess battery impact.

For a same-binary comparison, launch with `CR3_DISABLE_PAGE_PREFETCH=1` in the
environment to disable preparation (any defined value disables it). Compare
with the variable unset, using the same book, typography and refresh settings.
Measure cold launch and cached reopening separately from page turns; record
both typical and slowest turns, including rapid repeats and direction changes.
Visible e-ink completion needs physical-device measurement. ARM/QEMU regression
results establish bitmap equivalence and cache/position behavior, not a speed
advantage over KOReader.

The packed 2-bit refresh detector also checks all four pixels per byte and
both old/new gray values. Previously it compared the new buffer to itself and
missed the fourth pixel, incorrectly selecting black/white menu updates.

Matching full-buffer grayscale copies now use bulk memory transfer when the
destination clip covers the entire image, offsets are zero, and pixel format,
dimensions and stride match. Partial clips, offsets and color conversions keep
the established drawing path; empty clips leave the destination untouched.

For single-page solid-background FW6 views, battery, frontlight and clock changes
mark cached headers for repaint instead of discarding book text. Both current
and prefetched page images survive; the header is refreshed when displayed.
Prefetched headers are also refreshed on arrival so progress reflects the actual
reading position. Loading overlays, textured backgrounds, two-page views, scrolling and threaded
frontends retain full image invalidation. Layout and typography changes still
invalidate the complete image cache. No additional page buffers are allocated.

The `gray-buffer-copy` ARM regression covers all grayscale formats, full/self
copies, empty/partial clips, offsets, padded strides and grayscale-to-color
conversion. Frontlight regressions compare cached status updates with fresh page
renders, verify unchanged book pixels and retained current/next images, and cover
top/bottom/hidden status, inverted colors and scrolling fallback.

## Shared OTA release staging

Settings exposes **Check for updates**, **Check for updates automatically** and
**Version** (the installed version is visible in its row and detail dialog).
The revised shared descriptor at `ota/pocketbook-armv7-softfp-api.txt` begins
with `CR3-OTA-SHARED-2`, then family, SemVer, SHA-256 and model/minimum-API pairs.
The original `CR3-OTA-SHARED-1` channel retains tested model/firmware pairs for
earlier clients; both channels reference the same ZIP. An incompatible descriptor cannot initiate a download;
the downloaded archive independently carries `package-family.txt` and
`firmware-api-compatibility.txt`, checked before a ready marker is written.
The old exact-version file is also retained for earlier update extractors.
The shared launcher switches verified assets, recovers interrupted switches and
rolls back a failing first run while preserving user assets and reading state.

The website repository's `scripts/prepare-shared-coolreader-release.py` prepares
immutable install/source files, release metadata and the shared descriptors
in a staging directory. It does not deploy them. Publish the immutable files
before replacing the channel descriptor; retain previous versions for rollback.
Existing manual-only shared candidates need one USB update to gain this launcher.

## Firmware startup compatibility (1.0.4)

The shared runtime entry point is packaged at `system/share/cr3/bin/cr3-pb.app`;
its single ARM executable is `bin/cr3-pb-executable.app` in the same directory.
`runtime_executable` in build metadata identifies the ELF file whose hash binds
all test reports. The entry point sets `glibc.rtld.execstack=2` for its child,
following [KOReader's PocketBook workaround](https://github.com/koreader/koreader/pull/15730).
It preserves other inherited glibc tunables. No system firmware files are patched.

Startup probes on the primary and three additional firmware runtimes execute
this production entry point before the ARM executable. ELF inspection records
PT_GNU_STACK policy throughout the dependency closure. Host regression tests
exercise a frozen 1.0.3 launcher, old extraction permissions, OTA installation,
rollback, spaces in book paths and child exit codes. These checks do not emulate
the physical reader's kernel policy or establish that the unlogged InkPad 4
report is resolved. Firmware versions were rechecked on 2026-11-05.

## Revised 1.0.4 firmware policy

`pb_firmware.h` parses the numeric major/minor/build suffix, including firmware
with alphanumeric model prefixes. It chooses the highest known API level not
newer than the installed version, following KOReader's policy. The current known
levels are 610 and 611; every registered model currently requires at least 610.
The build still uses its common SDK 6.10 interfaces. Exact firmware in the device
registry remains provenance for reproducible regression and ABI checks, not a
runtime allowlist. New patch/build numbers are admitted automatically; this does
not prove compatibility with unexamined firmware libraries or physical controls.

V2 OTA descriptors and embedded API rules are checked independently. V1 metadata
and firmware pairs remain for old clients. Future packages can raise their minimum
API without being offered to a client that only knows an older interface level.
The user explicitly requested republishing version 1.0.4; the original package,
source/tag and checksums are archived before replacement. Existing 1.0.4 installs
need USB reinstallation, since the installed version compares equal.
