# SD-card plugins

Ported from CrossPoint's SD plugin system (see its `docs/sd-plugins.md`). A plugin is a folder on the card:

```
<root>/<name>/
    manifest.json     title, description (optional)
    device.json       on-device catalog / events manifest (optional)
    plugin.js         browser-side plugin (optional)
    README.md         usage notes, shown on the device (optional)
```

Roots, earlier wins on a name clash: `/.inkopt/plugins`, `/.crosspoint/plugins`, `/plugins`, `/.plugins`.
A folder holding an `.installing` file is skipped until the installer removes it.

## Switch

**Settings > System > Plugins** (default off). A card that already holds plugins is switched on once at the
first boot of this version; after that the setting is yours. Turning it off hides the Home entry and the
discovery, and deletes nothing.

## What works

- **Home > Plugins** lists every plugin with its title, description and installed version; the folder is rescanned
  each time the list opens and event subscriptions are re-read.
- Confirm opens the plugin's on-device catalog (`device.json` `browse`), or its `README.md` as paged text.
- **Hold Confirm** (1 s) removes a plugin folder after a confirmation. Only `<root>/<name>` can be removed.
- Catalogs: JSON and XML, paging, named lists (fixed and fetched; `lists_headers`, `lists_items`, `lists_fields`,
  `{list_id}`, per-list `requires`), compatibility filtering, plugins with updates first, details page, sign-in,
  single-file and bundle installs. An error answer's `error`/`message` text is shown under the HTTP status.
- Events (`device.json` `events`): see `docs/plugin-hub.md`. At sleep at most 4 requests within 15 s are sent; the
  rest stay queued.
- Web page `/plugins`: runs `plugin.js`, jump list with versions, job queue.
- A book downloaded by a plugin appears in the Library on its next opening.

## Protocol reference and own server

Full reference, the hosting server (`tools/plugin-hub`) and the TLS modes: `docs/plugin-hub.md`.
