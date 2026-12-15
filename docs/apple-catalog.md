# Apple catalog / licensed local music (experimental)

Open PLATENDOOS → Preferences → Track list → Apple catalog → Browse Apple catalog. Search by title, artist or album and choose a two-letter storefront (default US). Search uses Apple's public iTunes Search API for song metadata only; this is not the complete Apple Music catalog, does not browse your personal Apple Music library or playlists, and does not require Apple credentials. No streaming or preview audio is requested. The existing disabled Apple Music playback on macOS is unchanged.

## Connecting the authorized provider

No acquisition service ships with this feature. The browser works independently and Get & load is disabled until a provider is registered. Implement an adapter in a separate mod (see mods/applecatalog.h), register it through the existing service mechanism, and enable it only when configured:

```cpp
#include "../core/rbmod.h"
#include "applecatalog.h"
// Implement acquireLicensed using your independent, rights-authorized provider.
// Signature: bool(const rbm::applecatalog::Track&, rbm::applecatalog::Download*, std::string*)
// Register using your adapter mod name and its enabled flag:
// RBM_PROVIDE("myprovider", "applecatalog.acquire", acquireLicensed, &g_on);
````

The Track carries the iTunes catalog ID, title, artist, album and storefront. Match these to the provider's exact recording; do not silently substitute a remix or preview. Provider must supply an independently licensed full MP3 and explicitly confirm persistent local DJ use via licensedForLocalUse. Apple Music subscriptions do not grant MP3 download rights. Never capture, decrypt, convert or save Apple Music streams. On ambiguous matches, missing permission, missing credentials, or failed acquisition, return false with a user-safe message. Keep credentials in plat::secretSet/secretGet (OS credential storage), not in git, logs, configuration or webview state. Enforce HTTPS, timeouts, a 100 MiB response limit while receiving data, and provider-side integrity checks. The interface runs off the main thread; return only complete data, never a URL or a partial file. The local header check is not a decoder or proof of rights; adapters must validate the recording and entitlement.

## File and deck handoff

Select an idle deck, then Get & load. One search/acquisition is allowed at a time. Results are resolved against the native track list, not a filename or download URL supplied by the page. The mod checks the MP3 size and frame headers, writes atomically under configDir()/licensed-music, and uses a storefront/catalog-ID/content-hash filename. An identical file can be reused after authorization; no automatic eviction or background bulk download. These files are permanent user music, not stems cache data. Manage them in Finder/Explorer; deleting a file can break its collection entry.

On completion the mod rechecks that the requested deck is idle and its path has not changed. If the exact local path is already visible in the main rekordbox list, it requests a normal deck load using listLoadTrack. Otherwise it reveals the MP3 in Finder/Explorer so the user can drag/import it. A first-time direct local-path import/load API is not yet verified and is deliberately not implemented by forging database records or invoking Apple Music internals. Once a file is imported and its row is visible, Load local track requests normal loading. Analysis, waveforms, cues and stems then follow rekordbox's ordinary local-track path. A changed or active deck is never auto-replaced by this mod.

## Validation / remaining work

Run `c++ -std=c++20 tools/dev/applecatalog_test.cpp -o /tmp/applecatalog-test && /tmp/applecatalog-test` for the standalone helper tests. For integration, build on macOS/Windows with the usual build scripts; open the browser, search and check the missing-provider state, then test an adapter with a public-domain or independently licensed fixture. Verify failed entitlement, malformed MP3, write failure, repeated acquisition, deck becoming active during acquisition, new-file reveal, visible local row loading, and ordinary local analysis. The full platform builds, live catalog and rekordbox deck handoff have not been tested from the GitHub connector environment. Automatic first-time import and full Apple Music catalog/library browsing remain follow-up work. No protected playback code was changed.
