# PumpoMat · Local firmware updates over Wi-Fi

[Software](README.md) · [Web milestone 5](WEB-PLAN.md) · [USB installation and recovery](NETWORK.md#fresh-esp32-installation) · [SIL](SIL-PLAN.md)

**OTA 6 · ESP32 adapter.** Setup → Firmware update accepts signed test packages in the simulator. The ESP32 adapter is implemented and gated for bench commissioning. Standard builds remain USB-only. The operator chooses a file on a phone or computer connected to the controller's local network. The controller never looks for releases online. GitHub checks, unattended installation, Railway access, partition changes and remote recovery are outside this milestone.

## Operator journey

1. **Prepare once over USB.** Install an OTA-capable controller build with the matching web app, trusted update public key and verified bootloader on the [current flash layout](pumpomat-4mb.csv). Retain a known-good USB recovery set. Existing firmware cannot add its own first upload endpoint.
2. **Open Sprinkl → Setup → Firmware update.** Show this section independently of the simulator's full Setup capability. Display device identity, running build, last update result and readiness. Require a signed-in operator on the station LAN. Hide the action on unsupported devices and explain how to enable password protection if currently off.
3. **Choose one local file.** Choose `PumpoMat-<version>.pmu` containing the application and its matching Sprinkl assets. Show current and candidate versions, board, size and compatibility. Selecting or reviewing the file cannot start an update. Reject a bare binary or a mismatched build with a specific reason.
4. **Review and approve.** Send the small signed manifest for validation. Require an explicit Install action in Sprinkl before requesting maintenance. With Local approval ON, show the same candidate version on the TFT and require a fresh physical approval within 60 seconds. With it OFF, the controller may approve that request immediately after checking all interlocks. Explain that watering is paused during installation and the controller will restart. If busy, leave the current job alone and ask the operator to retry later.
5. **Transfer and check.** Show device-acknowledged progress, then Verifying, Restarting and Checking controller. Allow cancellation before activation. After activation, explain that closing the page does not stop the restart. Never offer to turn off power.
6. **Reconnect.** Check the same device, new boot identity, accepted build and web bundle. Reload the matching UI and sign in again as needed. If the address changes, use the TFT address. Distinguish confirmed success, return to the previous version and an unknown result. A dropped socket alone cannot establish success.

## Package and trust

- Extend the local [PlatformIO web build](tools/web_build.py) with an explicit packaging step for `watercontroller`. Combine `firmware.bin` and `web/sprinkl.pmw` from the same build. Reject `network_check`, `stats_flash_check`, bootloaders, complete flash dumps, partition tables and filesystem images.
- Define a bounded, versioned binary manifest with product and board IDs, layout ID, release sequence, display version, build ID, minimum updater version, settings compatibility, exact lengths, SHA-256 digests for both files and the firmware's expected web pin. The [web bundle](tools/web_bundle.py) has a trailing digest of its payload. Distinguish that pin from the digest of the entire file.
- Sign the manifest using an established signing library. OTA 1 uses ECDSA P-256 with SHA-256. Keep the owner's private key outside the repository, browser, controller and ordinary CI. Pin only the public key in the USB bootstrap build. Use separate fixture keys in SIL. Decide key custody and recovery before producing a real signed package. No real keys are needed for planning or CI.
- Verify the signature on the device before accepting payloads. Bind the exact reviewed manifest to the upload and verify both streamed files before activation. A digest checks integrity. The signature authenticates the publisher. Reject older or same-sequence packages through the browser. Permit bootloader recovery to the last confirmed image. Advance the accepted sequence only after successful confirmation. Document USB recovery for a lost signing key.
- Keep the update local. The existing [ESP32 server](src/EspNetwork.cpp) uses HTTP. Require a trusted LAN, password-protected session, exact device host and origin, physical approval when enabled, and a short-lived, single-use transaction bound to the session, device boot and manifest. HTTP does not provide confidentiality. Keep credentials, tokens and private build data out of URLs and logs. Deny anonymous access, legacy keys, provisioning AP, cloud commands and concurrent writers.

## OTA 1 · Local package tools

The [packager](tools/ota_package.py) reads only the current production build directory. It checks the generated partition table, application format and appended SHA-256, the embedded controller identity, the Sprinkl container and its pinned digest. The application hash is the build ID. Build a fresh matching pair before packaging. A package can contain private firmware configuration. Keep it local.

**Testing without owner keys.** From SW, use `uv sync --locked` and the normal Release build. CTest runs [ota_package](tools/test_ota_package.py) against the real compiled profile outputs and the [Windows verifier](tools/ota_verify.cpp). For a focused rerun use the following command.

```powershell
.\.venv\Scripts\python.exe tools/test_ota_package.py build/Release/ota_verify.exe -v
```

Tests generate ephemeral P-256 keys and signed fixtures in a temporary directory. They exercise both profiles, malformed and incompatible manifests, overflow, missing or trailing bytes, changed images, a different signing key, sequence checks and a valid replacement web bundle that does not match the application. No fixture keys or signed packages ship with the build.

**Future operator signing.** These example commands assume an existing encrypted P-256 private PEM outside the repository. The password is prompted locally. The first command builds firmware, the second signs it, and the third checks release 42 against an example last-confirmed sequence of 41. Each output must have a fresh filename. Export the public key once and retain a trusted copy separately. Later invocations can omit `--export-public`. Never trust a public key supplied alongside an incoming update.

```powershell
pio run -e watercontroller
.\.venv\Scripts\python.exe tools/ota_package.py --version 1.2.0 --sequence 42 --key C:\Keys\owner.pem --export-public C:\Keys\owner-public.bin
.\build\Release\ota_verify.exe .pio\build\watercontroller\PumpoMat-1.2.0.pmu C:\Keys\owner-public.bin 41
```

**OTA 1 verified locally.** All 34 CTest groups passed, including six package test cases and 158 Python SIL scenarios. Edge passed. Both ESP32 profiles and the statistics bench compiled. The normal application uses 1,250,448 bytes (73.39%) and 55,548 bytes of static RAM. The test package was 1,285,820 bytes including 35,148 bytes of web assets and the 224-byte signed header. The Windows verifier ran against both valid and rejected inputs. The ESP32 verifier was compile-checked only. Runtime resource use and board verification remain open.

### PMU v1 wire format

The [shared validator](src/OtaPackage.cpp) verifies an exact 224-byte header against a separately supplied 65-byte uncompressed SEC1 public key. It checks the declared total against the actual package size before reading either payload. Payload verification uses reads of at most 512 bytes. Windows uses CNG and ESP32 uses mbedTLS. The Python signer uses [cryptography](https://cryptography.io/en/latest/hazmat/primitives/asymmetric/ec/).

| Offset | Bytes | Meaning |
| ---: | ---: | --- |
| 0 | 8 | ASCII PMOTA followed by bytes 01 00 00 |
| 8 | 20 | Five little-endian uint32 fields for board 1, layout 1, production profile 1, updater 1 and settings schema 22 |
| 28 | 16 | Four little-endian uint32 fields for increasing release sequence, image bytes, bundle bytes and identity offset relative to the image |
| 44 | 20 | Display version of 1–19 ASCII characters with zero padding |
| 64 | 96 | SHA-256 of the complete firmware, complete web file and web payload excluding its digest trailer, in that order |
| 160 | 64 | Signature over bytes 0–159 using ECDSA P-256 and SHA-256, fixed-width big-endian r followed by s |
| 224 | Variable | Exact firmware image followed by the matching Sprinkl bundle, no trailing bytes |

The generated `WebPin.h` binds the web pin to a 48-byte build record. It consists of PMBUILD1, the board, layout, profile and settings bytes, the little-endian bundle size and the 32-byte pin. The network test profile carries profile 2. The statistics bench lacks this record. Rebuild earlier firmware for schema 22 before packaging. The sequence policy is checked against a caller-supplied value. Device key provisioning, durable sequence storage, ESP-IDF image checks and boot confirmation belong to later phases.

## OTA 2 · Controller approval

The [controller](lib/PumpoMat/src/PumpoMat.cpp) owns [maintenance](lib/PumpoMat/src/OtaMaintenance.h). A future authenticated adapter must first verify the signed manifest with OTA 1 and pass it to the controller thread. The controller copies the manifest and issues a per-boot ticket. A competing request cannot replace it. The adapter must revoke the ticket when its session ends and check the exact session, ticket and manifest on the controller thread before each transfer step.

- **Requested.** Wait for a controller iteration. Refuse busy screens, commands, jobs, a full tank, protection faults, pending storage and imminent scheduled starts. An enabled schedule requires a reliable clock.
- **Review.** Wake the TFT and show the candidate version, pause and restart warning, and a 60-second countdown. Require all buttons released after 500 ms and a fresh press of Approve alone. Cancel, STOP or expiry leaves no approval.
- **Approved.** Inhibit starts and settings edits. Keep sampling inputs, clock, protection and STOP. The provisional limit is five minutes from approval. Revisit this limit after measuring real transfers and reboot time on hardware.
- **Release.** Invalidate the ticket before resuming normal control. A full tank or imminent watering preempts the update. The original scheduler handles due, elapsed and already claimed starts. No update writes to the watering balance or history.

The [controller tests](tests/ota_maintenance_tests.cpp) use the virtual clock and inputs. The [GUI tests](tests/gui_tests.cpp) capture both TFT states. OTA 3 adds virtual storage and boot, OTA 4 connects the authenticated simulator API and OTA 5 adds the browser interface.

**OTA 2 verified locally.** All 35 CTest groups passed, including 158 Python scenarios. Edge passed. Both firmware profiles and the statistics bench compiled. The production image uses 1,251,712 bytes (73.46% of one slot) and 55,724 bytes of static RAM. The approval and maintenance screens were checked in the simulator. No hardware installation was attempted.

## OTA 2.1 · Configurable local approval

On the controller or simulated TFT, open **Setup → Connectivity → Firmware update**. Use **Change** to toggle **Local approval**, then **Save** to persist it independently of other Setup edits. **Back** prompts you to stay, discard or save a changed policy. A failed save leaves the previous policy active.

| Local approval | Behaviour after a trusted installation request |
| --- | --- |
| **ON** (default) | Wait for a physical button press. Cancel, STOP or 60 seconds without approval ends the request. |
| **OFF** | Skip the TFT question. The controller loop checks idle conditions before granting the same five-minute maintenance window. The TFT still shows the candidate, countdown, Cancel and STOP. |

Only the local panel can change this policy. Sprinkl displays the current setting. Both modes require an explicit install request, an authenticated session on the station LAN, a valid signed manifest, matching session and ticket, and all watering interlocks. Never start from preview, file selection or an automatic retry. OTA 4 supplies the trusted request from the simulator API.

The policy lives outside the web-editable settings. The simulator saves it in the local firmware profile. ESP32 stores a 360-byte `meters22` record, preserving the complete 352-byte `meters21` prefix. Older records, an unknown value and factory reset all require local approval. There is no migration write at startup. The build identity and package compatibility field now use schema 22. Earlier firmware will not see subsequent settings saved under the new key.

**OTA 2.1 verified locally.** All 35 Release CTest groups passed, including 158 Python scenarios. The GUI tests checked the preference across simulator restarts. Edge passed. Both ESP32 profiles and the statistics bench compiled. The normal application uses 1,252,528 bytes (73.51% of one slot) and 55,724 bytes of static RAM. ESP32 storage migration and physical updates still need board verification.

## OTA 3 · Virtual storage and boot

[VirtualOta](targets/sil/VirtualOta.cpp) mounts an isolated directory on a [SIL runtime](targets/sil/Runtime.cpp) before startup. The fixture creates a temporary signing key and provisions the initial signed pair in a fresh directory. Opening the same directory with the trusted public key restores the confirmed sequence, active file indices and last durable result. OTA 4 uses a separate fixture directory beside the local executable. Without those files the simulator does not advertise updates. Packages remain inert bytes. The simulated controller runs the same compiled controller code throughout, and the desktop server retains its built-in assets.

1. **Review.** Check the OTA 1 signature, sequence, compatibility, sizes, active pair and storage budget. Allow 655,360 bytes of simulated filesystem space, including retained bundles, other file usage, the complete staged bundle and 128 KiB reserve. Hand the exact candidate to the OTA 2 controller.
2. **Receive.** After approval, accept ordered chunks up to 4 KiB for the bound session and ticket. Write the inactive app slot and a separate web staging file. An interrupted transfer cannot resume halfway. Retry from offset zero with a new request.
3. **Verify and select.** Read back the signed pair, publish the staged bundle to the other web position, record intent, recheck both pairs and select the candidate last. Each step has its own simulated commit boundary. Atomic file replacement models the boot record. Duplicate records detect accidental metadata damage. The approved sequence changes only on confirmation.
4. **Trial.** Persist the trial marker before running setup. Keep the controller loop and outputs inhibited through setup and the simulated readiness check. Check the actual output commands, settings status and matching files. Scheduler and server readiness are simulated. A ten-second board timer also covers a frozen MCU. Confirmation does not depend on the browser.

| Interruption | Next boot |
| --- | --- |
| During receiving, verification, web publication or intent | Keep the previous pair, discard incomplete staging and report interruption. |
| After selection but before trial | Validate the selected pair and attempt one trial. |
| During trial, failed readiness or watchdog expiry | Restore the confirmed pair. Never repeat an unconfirmed trial. |
| After confirmation | Use the newly confirmed pair, including after reopening the directory. |
| Damaged boot record or unavailable confirmed pair | Inhibit outputs and show USB recovery instructions. |

The [fixture generator](tools/prepare_ota_sim.py) signs a small seed pair and the real compiled ESP32 and Sprinkl artifacts with an ephemeral test key. [Native tests](tests/ota_storage_tests.cpp) cover all four starting slot and web combinations, repeat updates, stale versions, cancellation, STOP, full tank, short writes, capacity loss, corruption, metadata failure, power cuts, frozen and failed trials, retained settings and history, and safe retries. After a Release build, run the focused suite from SW with `ctest --test-dir build -C Release -R "^ota_" --output-on-failure`.

**OTA 3 verified locally.** All 36 Release CTest groups passed, including the new virtual storage tests and 158 Python scenarios. Edge passed. Both ESP32 profiles and the statistics bench compiled. The production image remains 1,252,528 bytes (73.51% of one slot) with 55,724 bytes of static RAM. These tests demonstrate simulator recovery only. Hardware rollback remains unverified.

## OTA 4 · Local API

The [desktop server](desktop/NetworkHost.cpp) exposes [OTA requests](desktop/OtaApi.cpp) on the simulator's loopback port only. The local Release build prepares `build/Release/ota-sil` beside PumpoMat.exe. It contains the fixture public key, signed seed, `next.pmu` (sequence 2) and `third.pmu` (sequence 3). The signing key is discarded. The first launch provisions `flash` there and subsequent launches reuse it. Rebuilding preserves the directory and its original test packages. The simulator never installs a package into the Windows executable or onto a board.

An operator with a valid session and password protection ON sees `ota` in the features from `GET /api/v1/info`. Use the same exact host and port throughout. Send the session via `X-PumpoMat-Key`, and the matching HTTP Origin on every POST. The password itself, public viewing mode, a provisioning access point and a cloud command cannot authorize an update. Keep the simulator running at 1×. Request paths below are relative to `/api/v1/ota/`.

| Request | Input and response |
| --- | --- |
| GET status | Current version, confirmed sequence, local approval setting, phase, maximum chunk size and last durable result. Supply the transaction ID to read its acknowledged offset. |
| POST review | Send the 224-byte signed header as binary and the full package length as decimal `X-PumpoMat-Size`. Validate the candidate and return its version, sequence, sizes and a random ID. No maintenance or flash write. |
| POST install | Empty body and transaction ID. HTTP 202 queues a controller request. Poll for `receiving` after any physical approval. |
| POST chunk | Send up to 4,096 bytes with decimal `X-PumpoMat-Offset`. Offset zero is the first firmware byte after the header. Continue directly into the web bundle. The reply contains the next expected offset. Completing the payload triggers validation and virtual boot. |
| POST cancel | Empty body and transaction ID. Discard the review or stop staging before boot selection. The existing watering STOP endpoint can also stop active maintenance. |

Use `application/octet-stream` and Content-Length for binary requests. The server limits each request to 8,192 bytes including headers, caps concurrent sockets at 16 and waits up to ten seconds for a complete request. It accepts one transaction at a time. Keep the ID in memory and send it only via `X-PumpoMat-Request`. Other tabs cannot recover it from status. A review expires after 60 seconds. Transfer inactivity expires after 30 seconds. Either simulated or elapsed time can expire a request. Status reads do not extend a deadline. The controller retains its own five-minute limit.

After a lost acknowledgement, query status with the ID before sending more data. Duplicate and out-of-order chunks return HTTP 409 without advancing the offset. After a restart, sign in again and query status without an ID to reconcile the result and confirmed sequence. Never automatically resubmit an Install request. Session revocation, station loss or pausing invalidates an incomplete transaction when observed by the host.

The [loopback suite](tests/ota_api_tests.cpp) uses temporary fixtures, the actual TCP listener, simulated TFT buttons and a complete signed upload. It checks authorization, split requests, bounds, contention, stale tickets, expiry, lost responses, STOP, controller progress and reconnection. Run it with `ctest --test-dir build -C Release -R ota_loopback --output-on-failure`.

**OTA 4 verified locally.** All 37 Release CTest groups passed, including the authenticated OTA loopback test and 158 Python scenarios. Edge passed, both ESP32 profiles compiled and the statistics bench built. The normal application still uses 1,252,528 bytes (73.51% of its slot) and 55,724 bytes of static RAM. PumpoMat.exe launched with its own seeded virtual flash. No physical firmware was installed.

## OTA 5 · Sprinkl

### Try an update in the simulator

1. Run the Release simulator at 1×. Leave the controller on Home with password protection enabled. Open **Network → Open Sprinkl web app** and sign in. Refresh an already open browser tab to load the new interface.
2. Expand **Setup → Firmware update**. Check the address, running version, last result and Local approval setting. A controller without the OTA capability shows an explanation instead of a file picker.
3. Select `SW/build/Release/ota-sil/next.pmu` for the first update or `third.pmu` for the second. The simulator keeps the installed sequence across launches. It rejects equal or older sequences. These packages work only with the fixture key from the same simulator directory.
4. Check the proposed version, file sizes and restart warning. Only the signed header has been sent. Select **Install update** within 60 seconds. If Local approval is ON, press **Approve** on the simulated controller. **Cancel** remains available during transfer until the final chunk.
5. Keep the page open and the controller powered. The progress bar tracks acknowledged bytes. After verification and the final boot, sign in again to see the confirmed version or rollback result. Virtual installation leaves PumpoMat.exe and its embedded Sprinkl resources unchanged.

### Reconnection and browser verification

The [web client](web/app.js) reads the package in slices up to 4 KiB. After a lost acknowledgement it asks for the current offset. It continues only if the controller confirms that exact chunk. The client never replays an Install action or blindly resends data. Only the expected version and sequence are kept in session storage for result comparison. The file, review ID and upload position are never restored.

The simulator reports startup until the controller is ready, including a possible second boot during rollback. Sprinkl reloads the app at the same origin and requires a new session. If the result remains unknown, check the address on the controller under **Setup → Connectivity → Web access**, open that address manually and check the running version. The page never searches for or sends credentials to another address.

Run `uv run tests/web_shell.py --ota-only` from SW after a Release build. The [Edge scenarios](tests/web_ota.py) use temporary copies of the seed and public key. They check narrow and desktop views, wrong files, cancellation, physical refusal, successful installation, a lost acknowledgement, rollback and an unreachable address. The full Edge run also checks unsupported controllers. Preview and result screenshots are in `build/web-test`.

**OTA 5 verified locally.** All 37 CTest groups passed, including 158 Python scenarios. All four OTA Edge scenarios and the full browser suite passed. Both firmware profiles and the statistics bench compiled. The production image uses 1,252,528 bytes (73.51% of one slot), 55,724 bytes of static RAM and a separate 38,900-byte compressed web bundle. Hardware installation and physical rollback remain unverified.

## OTA 6 · ESP32 adapter

**Hardware acceptance is pending.** Continue using USB until the isolated board checks in OTA 7 are complete. No production signing key, bootloader fingerprint or hardware result is included. The local server uses HTTP. Use a trusted, isolated network, with password protection on. A signed package authenticates its contents but does not encrypt the connection.

### Commissioning prerequisites

- Use the [USB procedure](NETWORK.md#fresh-esp32-installation) and retain a known-good recovery set. Verify the installed bootloader supports rollback on this board. The Arduino SDK build flag alone cannot establish that. Record the SHA-256 of the full installed boot region from offset 0x1000 through 0x7fff, including padding. Pin only a separately verified bootloader.
- For a supervised build only, supply the ignored file `src/OtaOwner.h` to [OtaTrust.cpp](src/OtaTrust.cpp). Define `const ota::PublicKey ownerKey` containing the 65 exported public bytes and `const uint8_t bootDigest[32]` containing the 32 binary digest bytes. Use the same trust configuration for bootstrap and updates. Keep the private key offline. The network-check profile ignores this header. No code on the ESP32 loads the simulator key.
- The adapter checks the running and next partitions, boot selection, rollback configuration, installed boot digest, current web pin, OTA state and journal. A new journal starts with USB at sequence zero. A mismatched journal blocks further updates. The operator must also have password protection and an authenticated station-side session. The access point and legacy password routes cannot start installation.

### Transfer and recovery

[EspNetwork](src/EspNetwork.cpp) routes authenticated requests to [EspOta](src/EspOta.cpp). The web task holds one 4 KiB binary buffer on the heap. It checks the available stack and largest free heap block at review. The controller task owns the approval prompt and interlocks. The web task rechecks the session and deadlines, then requests a final input scan before switching slots. The serial log reports task stack margins and heap during an update for bench measurement.

[Transfer](src/OtaAdapter.cpp) splits chunks at the application boundary, closes the ESP-IDF writer and reads both payloads back for verification. [WebAssets](src/WebAssets.cpp) checks the staged bundle before replacing only the unselected file. The running UI stays selected. LittleFS must have the rounded bundle size plus 8 KiB overhead and 128 KiB reserve. No OTA path formats the volume.

The `pmota/boot1` NVS record retains the accepted slot, sequence, version and pin. It records an interrupted transfer before staging and a trial identity before selecting the next boot partition. Startup reconciles the actual slot after a reset. An old slot with outstanding intent records rollback and never retries activation. An already validated candidate can finish journal confirmation after a power loss.

During a trial the Arduino hook defers acceptance. Output commands stay inhibited through setup. A 20-second timer bounds startup. Confirmation requires a rollback target, readable settings, safe output registers, matching assets, initialized Wi-Fi and a local HTTP listener with the protected web configuration. Internet and browser reconnect are independent of confirmation. A failed trial requests rollback. If that fails, the controller keeps the outputs off and displays USB recovery guidance.

[Adapter SIL](tests/ota_adapter_tests.cpp) uses signed fixtures and a fake device with injected begin, app write, web write, close, read, corruption, publish, journal and selection failures. It also checks interrupted activation, trial health, reset after confirmation, rollback and rejection with the unprovisioned trust configuration. [Web storage SIL](tests/web_assets_tests.cpp) exercises publication from either active file.

### Local build measurements

**OTA 6 verified locally.** All 38 CTest groups passed, including 158 Python scenarios. The full Edge suite passed, including the four OTA cases. Both ESP32 profiles and the statistics bench compiled. No board was flashed.

| Profile | Image | Slot used | Free | Static RAM |
| --- | ---: | ---: | ---: | ---: |
| watercontroller | 1,268,128 B | 74.42% | 435,808 B | 56,260 B |
| network_check | 1,270,320 B | 74.55% | 433,616 B | 56,268 B |

The compressed web bundle is 38,900 bytes. Staging it requires at least 180,224 free bytes including block rounding, overhead and reserve. In both linked images the Arduino startup call resolves to the strong deferred-verification hook and the 65-byte public key is empty. The compiled HTTP and controller adapter functions have individual stack frames of 464 and 48 bytes respectively. These frames exclude nested calls. Measure peak task usage and remaining heap on hardware in OTA 7.

## Controller and storage

The [4 MiB map](pumpomat-4mb.csv) provides two 1,703,936-byte application slots and 655,360 bytes of shared LittleFS. At ET₀ 8 the normal application measured 1,250,224 bytes and the matching compressed web package 35,148 bytes. Measure each new build. Check the actual inactive slot and filesystem free space at runtime.

| State | Controller responsibility | Failure or interruption |
| --- | --- | --- |
| Idle → Review | Validate package identity, signature, version, size, layout, storage and authorization. Check for a known-good running image and matching web bundle. | Return a reason without reserving the controller or writing flash. |
| Awaiting approval (ON only) | Keep ordinary control running. Bind the TFT prompt to the exact candidate. Recheck idle state and available time at approval. | Timeout, user cancellation, a new job or changed session invalidates the prompt. |
| Receiving | The controller loop owns a maintenance lock. Stream bounded chunks to the inactive app slot and a staged web file. Acknowledge offsets and enforce length, ordering and deadlines. | Abort and discard incomplete staging. Leave the boot selection and active pair unchanged. A retry starts from the beginning. |
| Verifying | Validate the application image, both digests, web format, API and embedded web pin. Preserve the bundle matching the running image before publishing the candidate. | Any mismatch or storage failure keeps the current build usable. |
| Activating | Persist the candidate identity and prior build, then select the verified slot as the final activation step. Restart once. | Reconcile the persisted intent with the actual running partition after power loss. Never repeatedly activate an unconfirmed candidate. |
| Trial boot | Keep outputs inhibited. Check safe output state, scheduler and task startup, readable settings, matching web assets and local server readiness within a bounded window. | Failed checks or an unconfirmed reset must return to a verified previous image and its matching UI. If recovery fails, keep outputs off and display USB recovery instructions. |
| Confirmed | Mark valid, reconcile the accepted version and last result, release maintenance, re-evaluate inputs and resume normal scheduling. | A disconnected browser or unavailable internet cannot veto a healthy local boot. |

### Interlocks and recovery

- Refuse installation during watering, pump-out, refill, calibration, developer testing, settings changes, active protection faults or pending persistence. Reject an update if a scheduled start falls within the bounded installation window. Define the window from measured transfer and restart times. Never stop a running job just to install firmware.
- The network task may request maintenance. Only the controller loop can grant it. Continue monitoring inputs, STOP and watchdogs. Block new starts and configuration writes from every interface during maintenance. Abort before activation if a conflicting demand or fault appears. On release re-evaluate full-tank demand and retain existing missed-start and duplicate-start rules. Never replay elapsed starts or clear debt.
- Keep the bootloader, partition table, NVS, Wi-Fi credentials, calibration, schedule, balances, event receipts and statistics intact. Require backward-readable data during trial boot and defer irreversible migrations. Never format LittleFS to make room.
- Reuse the [asset verifier](src/WebAssets.cpp) and its [96 KiB limit and 128 KiB reserve](src/WebAssets.h). Its existing installer assumes startup. Separate staging from live selection. Protect the bundle actually in use, even when boot selected the prior file. Check free blocks, temporary files and history headroom. Do not overwrite the running bundle during HTTP reads.
- The installed Arduino-ESP32 2.0.17 core can accept a pending image during initialization. PumpoMat defers confirmation via its `verifyRollbackLater()` hook and confirms only after PumpoMat self-tests. Verify the linked behavior and the bootloader actually installed by USB before enabling OTA. Two slots alone do not prove rollback works. [Arduino startup implementation](https://github.com/espressif/arduino-esp32/blob/2.0.17/cores/esp32/esp32-hal-misc.c#L203-L238) · [ESP-IDF 4.4.7 OTA lifecycle](https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/system/ota.html)
- Keep the recovery dashboard at `/` independent of LittleFS. Provide status and USB recovery guidance there. A missing web bundle must never open an unauthenticated update route.

## Implementation phases and SIL acceptance

Use the same update state machine and checks in the simulator and firmware wherever practical. In PumpoMat.exe, use isolated virtual slots, fake boot outcomes and test-only packages. The simulator never executes an uploaded ESP32 image, replaces its executable or contacts a real controller.

| Phase | Deliverable | Tests required before proceeding |
| --- | --- | --- |
| **OTA 1 · Package** | Local packager, signed test fixtures, build identity and shared manifest validation. No HTTP writes. | Round trip a known pair. Reject incorrect profile, board, layout, sequence, key, signature, lengths, overflow, truncation, trailing data, changed payload and mismatched web pin. Check both firmware profiles still fit. |
| **OTA 2 · Controller** | Shared maintenance states, physical confirmation and idle interlocks with a simulated clock. | Exercise approval, cancellation, timeout, STOP, pending storage, competing sessions, calibration, active jobs, full tank, imminent watering, missed starts and recovery. Assert no actuator command during maintenance and no duplicate occurrence. |
| **OTA 2.1 · Local approval** | Controller-only ON/OFF preference with independent save and safe defaults. | Exercise both paths, Back, failed saves, invalid storage, profile restarts, factory reset and preservation across web settings saves. Check session and manifest binding, STOP, full tank and scheduled demand with approval OFF. |
| **OTA 3 · Virtual storage and boot** | Two virtual app slots, web staging, persistent update result, trial boot and fallback. | Inject disconnects, short writes, insufficient space, corruption and power cuts at each commit boundary. Start from either slot and either retained web file. Assert a matching bootable pair, unchanged settings and history, and safe retry after restart. |
| **OTA 4 · Local API** | Simulator-only capability and bounded review, transfer, status and cancellation requests. | Loopback tests for denied origins and roles, revoked sessions, stale tickets, out-of-order or repeated chunks, simultaneous tabs, deadlines, lost responses and reconnects. Verify bounded memory and controller responsiveness. |
| **OTA 5 · Sprinkl** | Setup → Firmware update with package preview, progress, errors and reconnect. | Edge desktop and narrow layouts. Test unsupported devices, wrong file, cancel, physical refusal, successful reboot, rollback, address change and unknown result. Verify no external requests and no automatic resubmission. |
| **OTA 6 · ESP32 adapter** | Stream through ESP-IDF OTA APIs, stage web files safely, defer boot acceptance and retain USB recovery. Gate availability on compatible boot and storage support. | Run shared fault cases through adapter fakes. Compile production, network check and statistics bench. Check partition fit, bundle size, reserved storage, task memory and startup hooks. Verify the normal build cannot accept simulator keys. |
| **OTA 7 · Verification** | Full regression report and supervised board commissioning. | Run CTest, Python scenarios, Edge and firmware builds. Repeat success, interrupted transfer, rejected package, failed trial boot and recovery on an isolated bench controller. Record hardware results separately. |

After each implementation phase, run the focused tests and the existing regression suite. Rebuild and launch the normal Release simulator for operator-facing changes. Keep GitHub release lookup and installation out of all seven phases.

## Hardware acceptance · pending

Use a spare controller with pump and valve outputs isolated and a known-good USB recovery set. Record the actual bootloader, flash layout, board revision, build IDs and hashes. Confirm both slot directions, prior-bundle recovery, interrupted power at staging and activation, Wi-Fi loss, low storage, failed startup and the normal post-update schedule. Check output levels throughout reboot, watchdog behavior, minimum heap, largest free block, task stack margin, transfer duration and retained data. Only claim automatic rollback after observing the older firmware and matching web app running again on the board.
