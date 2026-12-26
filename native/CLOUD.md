# Premium Cloud (النشر من المحرك + المشاريع الجماعية)

Premium Engine and Premium Games talk only to **Premium Cloud** (`native/src/cloud.*`, the store's `pc_*` data). Today Premium
Cloud is Firebase (accounts, data, files) + our GitHub repo for published builds; later it moves to our own servers and only
what is behind this layer changes.

## Pieces
- **Accounts:** the Premium Games account (Firebase Auth, email + password) signed in inside the editor (File > Premium Cloud).
- **Data (Firestore):**
  - `pc_games/{gameId}` the store page of a game made with the engine: owner, team `{uid: role}`, names, descriptions, tags,
    features, editions + prices, requirements, pictures, status. `pc_games/{gameId}/versions/{ver}` one per published build
    (storage path, sha256, size, notes, review state: `approved` at once for now).
  - `pc_projects/{pid}` a team project: members `{uid: role}` (owner, admin, developer, artist, tester), head change number.
    `changes/{n}` each submit (author, message, files `[path, sha256, size, deleted]`). `locks/{fileId}` who checked a file out.
  - `usernames/{name}` → uid (already the store's) to add members by their account name.
- **Files (Firebase Storage, Blaze):** `builds/{gameId}/{ver}/game.zip` (+ pictures `media/{gameId}/…`),
  `projects/{pid}/blobs/{sha256}` the team project's files, content addressed (only members read and write).
- **Live editing (Realtime Database):** `live/{pid}/{level}`: who is in, their camera, and each changed actor as it changes.
- **Our repo `premium-games-releases`:** its workflow (every few minutes) copies approved builds into GitHub releases and writes
  `catalog.json` (every published game's page and version.json). Premium Games reads the catalog (no database reads) and
  installs / updates from the releases.

## Roles
owner: everything (delete, roles) · admin: members, store page, publish · developer / artist: submit changes, lock files ·
tester: sync and play only.

## Status
- [x] cloud.cpp: HTTP (curl), sign in / refresh, Firestore, Storage
- [x] Publish window (store page, editions, requirements, team, build, review, done)
- [x] Team window: members, sync, submit, locks, history; levels saved one file per actor
- [x] Live editing session
- [~] Rules: Realtime Database live; Firestore pc_* and Storage written and tested, deployed once Blaze is on
- [~] Mirror workflow + catalog in this repo (its own premium-games-releases repo later)
- [x] Premium Games: catalog games in the store and library, install, ownership, prices
