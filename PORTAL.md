# Premium Games · Partner Portal

The portal (`docs/partner/`, at `premiumstudiogames.github.io/partner/`) is where the store is run, the way Steamworks and Epic's
Developer Portal run theirs. It is a page of the site, in the store's own look (`partner.css` follows `shell.js`), and it talks to
the same Firebase project as the store.

## One source for every game

| What | Where | Who writes it |
|---|---|---|
| A game's store page: names, texts, tags, editions, prices, requirements, pictures, status | `pc_games/<id>` | the portal (studio games, `official: true`) · Premium Engine (developer games) |
| Builds of studio games | GitHub workflows → `dist/<game>/version.json`, `versions.json` | CI |
| Builds of engine games | `pc_games/<id>/versions/<ver>` with `review.state` | Premium Engine, reviewed in the portal |
| Install sources | `docs/games.json` | the repo |
| Engine games' public list | `docs/catalog.json` | `premium-cloud-mirror.js` every 15 minutes |

`docs/games-data.js` stays as the **built-in copy** of the studio's games: the store shows it until the database answers, and a
studio game that was never saved in the portal keeps it. The first save in the portal moves the game's page into the database
(`gameToPage`); from then on the database is its source.

`docs/store-live.js` is the one bridge: `watchOfficial` listens to `pc_games where official == true`, and `applyOfficial` puts the
pages over the games list the store, the app (shell) and the phone (`m/`) already use. A page saved in the portal shows everywhere
at once. A new studio game made in the portal joins the list; a deleted page sends the game back to its built-in copy.

Prices are checked by the database too: `priceOf()` in `firestore.rules` takes the official page's price first, so an order or a
gift can't pay less than the portal says.

### Adding a field later
1. Add it to the editor (`formOf` / `saveGame` in `partner.js`).
2. Map it in `pageToGame` (and `gameToPage`) in `store-live.js`.
3. Allow it in the `pc_games` rule only if the rule restricts keys there.
Nothing else changes: the page model is open.

## Who may do what

- **The owner account** (the email in `isOwner()`): everything, including the team.
- **Team members**: `staff/<uid> { perms, name, username, by, at }`. Permissions:
  `all` · `store` (store pages) · `builds` (builds and review) · `players` (players, licenses, giving games) ·
  `orders` (payments, refunds, gifts, coins, subscriptions) · `pricing` (sales, codes, Premium Plus) · `reports`.
  Only the owner adds, changes or removes members. `can(p)` in the rules enforces each one; the portal only hides what the rules refuse.
- **Developers**: anyone in a game's `team` as owner/admin sees that game, its builds and its page.

## The log

Every change made in the portal writes `audit/<id> { by, byName, at, action, target, detail }`. Nobody can change or delete a line;
the owner and full admins read it (ACTIVITY LOG).

## Sections

Overview · Games (editor with live preview, unsaved-changes bar) · Builds · Payments · Players · Pricing · Reports (CSV export) ·
Team · Activity log. Arabic and English follow the store's language setting (`pg-lang`).

## Tests

`tests/rules.test.mjs` (the "portal:" block) runs in `.github/workflows/rules.yml` on every change to the rules.
