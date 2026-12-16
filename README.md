# ps5-plmgr-autoupdate

A PS5 payload that keeps the payloads in your
[PS5 Payload Manager](https://github.com/itsPLK/ps5-payload-manager) up to
date. The Payload Manager updates payloads one at a time. This one checks all
of them in one go: put it at the end of the autoload list, and every time you
jailbreak, it installs the updates that are waiting and exits.

By default it updates everything. You can change that in a small config file:
update only the payloads you name, or everything except the ones you name.

It starts nothing and stops nothing. An updated payload runs its new version
the next time it starts.

## Requirements

- Payload Manager 0.6.5 or newer. This is the first version with the Payload
  API.
- The Payload API turned on in the Payload Manager's settings. It is on by
  default. If it is off, the updater writes that to its log and exits.

Tested on firmware 11.60 with Payload Manager 0.6.6.

## Install

1. In the Payload Manager, add this custom source:

   ```text
   https://github.com/Knutwurst/ps5-plmgr-autoupdate/releases/latest/download/payloads.json
   ```

2. Install "Payload Updater" from that source.
3. Start it once by hand and read the log (see below). It creates its config
   file on the first start.
4. Add it to the **end** of the autoload list. If your other payloads need
   time to start first, put a delay entry in front of it. The updater also
   waits 10 seconds on its own, and up to another minute for the Payload
   Manager to answer.

The updater does not update itself, because it would replace the file it is
running from. Update it with the Update button in the Payload Manager.

## Configuration

The config file is `/data/ps5-plmgr-autoupdate/config.txt`. The updater
creates it on the first start. Edit it over FTP or any other way you reach
`/data`. Changes apply on the next start.

Default content:

```text
mode = all
# skip = kstuff-ng
# only = onionhen ftpsrv
```

| Key | Meaning |
| :--- | :--- |
| `mode = all` | Update every installed payload. This is the default. |
| `mode = only` | Update only the payloads listed under `only`. |
| `skip = ...` | Never update these. Works in both modes and wins over `only`. |
| `only = ...` | The payloads to update in `only` mode. |

The ids are the catalog ids of the payloads, for example `kstuff-ng`,
`onionhen` or `ftpsrv`. Separate them with spaces or commas. `skip` and `only`
may appear on several lines. `#` starts a comment.

Everything except kstuff-ng and onionhen:

```text
mode = all
skip = kstuff-ng, onionhen
```

Only these two, nothing else:

```text
mode = only
only = kstuff-ng onionhen
```

If you are not sure about an id, the log lists every payload it looks at.

If `mode` is anything other than `all` or `only` (a typo, for example), the
updater updates nothing and says so in the log. Unknown keys and ids with odd
characters are ignored and counted in the log. In `only` mode with an empty
`only` list, nothing is updated.

## What it does on each start

1. Waits a few seconds, then asks the Payload Manager for its API status. If
   the API is off or does not answer, it logs that and exits.
2. Reads `config.txt`.
3. Reads the list of installed payloads.
4. For each payload that the config allows, it asks for the update status. It
   asks the Payload Manager to refresh the catalog once per source, because
   the Payload Manager limits refreshes to one every two minutes.
5. If a newer version exists and the catalog could be checked, it asks the
   Payload Manager to install it. The Payload Manager downloads the file,
   verifies its checksum and replaces the old version. If anything fails, the
   old version stays. If the Payload Manager is busy, the updater waits and
   tries again, up to four times.
6. Shows one notification and exits.

Each payload is tried at most once per start. A failed update is logged and
skipped, never repeated.

## Log

`/data/ps5-plmgr-autoupdate/update.log` has one line per event with a UTC
timestamp, for example:

```text
2026-12-16 13:42:15Z Payload Manager 0.6.6, API enabled
2026-12-16 13:42:15Z config /data/ps5-plmgr-autoupdate/config.txt: mode all, 0 skip, 0 only
2026-12-16 13:42:29Z onionhen: updated v1.0.0-beta7 -> v1.0.0-beta8
2026-12-16 13:42:29Z done: 1 updated, 0 failed
```

Once the file passes 64 KB, it moves to `update.log.old`.

## What it never does

- Start, stop or restart a payload.
- Touch the Payload Manager's own files or the autoloader directories. It
  uses only the Payload Manager's HTTP API.
- Update payloads you uploaded by hand ("local" copies). They have no source
  to update from.
- Update the Payload Manager. It updates itself.
- Contact the internet. It talks only to the Payload Manager on the console,
  and the Payload Manager does the downloads.
- Run twice at once. A second instance exits.

## Build

Needs the [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk).

```sh
PS5_PAYLOAD_SDK=/path/to/sdk make all
```

The tests run on the host with AddressSanitizer and UBSan and need no SDK.
They include a run of the whole program against a mock Payload Manager.

```sh
make test
```

## License

GPL-3.0-or-later.
