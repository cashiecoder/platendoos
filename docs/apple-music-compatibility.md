# Apple Music compatibility investigation (macOS)

## Scope and checkpoint — 2026-12-14
Baseline: fork main at 180865198c4209fa0e8d0f8676bd8eb5c8c5fcde.
Reported: rekordbox 7.3.0 in Platendoos shows Track Loading Error. The user
subsequently corrected the initial report: Apple Music has never worked for
this installation. No prior working Platendoos baseline is claimed.

Source evidence: core/widevine_mac.mm documents Castlabs application-signature
and certificate checks and an intentional initialization shutdown. CHANGELOG.md
records this limitation in 0.6.1. build.sh and patcher/install_mac.mm sign the
modified app ad hoc. The vendor framework is not source-available here.
The existing protection and safe failure behavior must remain intact.

## Phase 1 — local baseline (completed)
From the root of a checkout of staging, run:

    bash tools/dev/apple-music-report.sh

If installed in other locations, pass the original and modified .app paths
as the first and second arguments. The script reads app version and signing
metadata, verifies signatures, checks for the mod library, and counts the
existing Widevine-disabled log marker. It never modifies the app, accesses
account tokens or audio, or prints raw log lines. Review output before sharing.

1. Quit both applications normally. Open original rekordbox alone.
2. Test loading an Apple Music track that has not been played previously.
   Record success or the exact error and whether a local track works.
3. Quit original rekordbox normally. Open Platendoos alone.
4. Repeat the same tests; record the version shown in the PLATENDOOS chip.
5. Run the report and share its output, the two playback results, and the
   installed Platendoos version. Do not share credentials or private keys.

A marker anywhere in the log may be historical. A valid macOS signature does
not imply authorization for protected playback.

## Decision gates
- Stock fails too: investigate official account/service/installation support.
- Stock works, modded fails with documented unsupported identity: retain the
  safe failure and seek authorization from AlphaTheta and Castlabs.
- Results disagree with source comments: collect a redacted crash summary
  and confirm the exact app build before making changes.
- Authorized SDK/signing configuration becomes available: implement vendor
  documented integration, verify fail-closed behavior for unauthorized apps,
  then test licensed playback and local-track regressions. Do not alter or
  spoof certificate checks or content protection.

References:
- https://developer.apple.com/library/archive/technotes/tn2206/
- https://castlabs.com/security/widevine-certification/

Vendor certification services exist; eligibility for this modified rekordbox
integration has not been established.

## Local validation — 2026-12-14
User ran the diagnostic successfully on macOS 26.5.2, arm64, with both apps
reporting rekordbox 7.3.0.0379. Both passed strict signature verification.
The stock app has AlphaTheta's Developer ID certificate and team ID; the
modified app is ad-hoc signed with no team ID. The mods library is present
only in the modified app. The log contained seven historical disabled markers.

| Test | Stock | Platendoos |
| --- | --- | --- |
| Apple Music | Works | Fails |
| Local MP3 | Works | Works |

These user-reported results match the documented limitation; they do not
independently reproduce the original Castlabs crash. The exact Platendoos
release is still unreported but is not required for the current decision.

## Status
Diagnostic script successfully exercised by user; baseline complete.
Native protected playback is blocked on vendor-supported authorization.
Next step: ask AlphaTheta whether an approved extension interface exists,
and Castlabs whether a third-party modification of this integration can be
authorized. See https://rekordbox.com/en/support/contact/ and
https://castlabs.com/contact/. General Widevine certification availability
is not proof of eligibility. No vendor inquiry has been sent.
No changes to build/signing, playback or DRM code. No claim of restored playback.
