# BookFerry fork — Bluetooth keyboard support on CoolReader 1.0.12

- Read Bluetooth button scan codes and reading actions from PocketBook's `system/config/global.cfg` without changing the file.
- Handle InkView extended key events for configured Bluetooth/USB keyboard buttons.
- Follow native reading actions such as `@KA_next` and `@KA_prev`; use Down/Up as next/previous page if no explicit action is set.
- Skip keys while menus or the on-screen keyboard are open, and turn only once per press.
- Retain the Flibusta EPUB footnote fixes and all upstream 1.0.12 features.

Install the package from this fork's successful GitHub Actions run. Bluetooth event delivery and file access must still be verified on the physical PocketBook.
