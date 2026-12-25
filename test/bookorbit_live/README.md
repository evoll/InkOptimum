# BookOrbit live check

Runs the firmware's BookOrbit protocol libraries (bookmarks, highlights with notes, statistics, identities, the highlight
position resolver) against a real server. It does not run the device code around them (`lib/KOReaderSync/BookOrbit*Sync`,
storage, Wi-Fi, TLS), so it checks the wire format and the server's behaviour, not the reader.

```
./build.sh <directory with ArduinoJson.h> /tmp/bo_harness        # needs g++ and libexpat
./run_live.py --harness /tmp/bo_harness --epub <book.epub>
```

Use a throw-away server: book 1 must be an EPUB with chapters `OEBPS/c1.xhtml` to `c3.xhtml` containing numbered English
paragraphs, the web account and the KOReader account are options of the script, and the script deletes that book's
bookmarks and highlights. A server was run from the BookOrbit sources with Node 24, pnpm 12 and PostgreSQL 16 with
pgvector (`init.sql` of the repository, then `dist/scripts/migrate.js`).

Last run: 2026-12-24, all checks passed (server commit `000ee3a`).
