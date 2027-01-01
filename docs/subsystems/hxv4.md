# Hxv4 archives

Hxv4 XP3 archives store name hashes instead of names and filter every file with
its own key. `cpp/core/archive/xp3/Hxv4.*` decodes them; it has no engine
dependency. Key material is game specific and never ships with the engine.

- Keys are read from `hxv4.key` next to the archive, or from the path in
  `KRKR2_HXV4_KEY`. `tools/hxv4/make_key.py` writes that file from a recovered
  parameter JSON. Never commit or redistribute it.
- Opening a file hashes the requested name: `SipHash-2-4(path + suffix)` and
  `BLAKE2s-256(file + suffix)`, both over UTF-16LE. `tTVPArchive::MapName` and
  `MapPath` do this, so real names are not needed.
- Once such an archive is open, the auto path table is keyed by file name hash
  for all sources (`tTVPArchive::AutoPathKey`), which keeps "last added path
  wins" across plain and hashed archives.
- The Android launcher checks the key before starting a game. If it is missing or
  does not match, the launcher offers to import one, tests it and saves it as
  `hxv4.key` next to the archive.
- Without a matching key file the archive is opened as an ordinary one and a
  warning is logged.
- Listing an Hxv4 archive returns hashes, not names.

`hxv4.key` layout (little-endian): `HXV4KEY1`, 6 holder words, table length and
words, 128 lanes (length, then parameter/operation pairs), 32-byte key, two
24-byte nonces, suffix length and UTF-16 suffix. Operation numbers follow
`enum Op` in `Hxv4.cpp`.
