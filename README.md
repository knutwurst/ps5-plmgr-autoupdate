# ps5-plmgr-autoupdate

**Payload Updater** keeps the payloads in your
[PS5 Payload Manager](https://github.com/itsPLK/ps5-payload-manager) up to
date.

The Payload Manager updates one payload at a time. This is a small payload
that does the whole round for you: it checks every installed payload, installs
the newer versions through the Payload Manager and exits. Add it to the end of
the autoload list and it runs on its own.

By default it updates everything. A short config file lets you update only the
payloads you name, or everything except the ones you name.

<p align="center">
  <a href="https://github.com/Knutwurst/ps5-plmgr-autoupdate/releases/latest">
    <img src="https://img.shields.io/badge/Download-latest%20release-22c55e?style=for-the-badge&logo=github&logoColor=white" alt="Download the latest release" height="42">
  </a>
  <a href="https://ko-fi.com/knutwurst"><img src="https://img.shields.io/badge/%E2%98%95%20Buy%20me%20a%20coffee-on%20Ko--fi-00BFA5?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Support me on Ko-fi" height="56"></a>
</p>

## Requirements

- Payload Manager 0.6.5 or newer, the first version with the Payload API.
- The Payload API switched on in the Payload Manager settings. It is on by
  default. If it is off, the updater says so in its log and exits.

Tested with Payload Manager 0.6.6.

## Install

1. In the Payload Manager, add this source:

   ```text
   https://github.com/Knutwurst/ps5-plmgr-autoupdate/releases/latest/download/payloads.json
   ```

2. Install "Payload Updater" from it.
3. Run it once by hand and look at the log. It creates its config file on the
   first run.
4. Add it to the **end** of the autoload list. If the payloads before it need
   time to start, put a delay entry in front. The updater also waits 10
   seconds on its own, and up to a minute more for the Payload Manager to
   answer.

The updater updates itself too, as the last step of a run. That works when you
installed it from the source above. A file uploaded by hand is a "local" copy
and has no source to update from. The new version starts the next time the
updater runs. To turn this off, add `skip = ps5-plmgr-autoupdate` to the config.

## Configuration

`/data/ps5-plmgr-autoupdate/config.txt`, created on the first run. Edit it
over FTP or any other way you reach `/data`. Changes apply on the next run.

```text
mode = all
# skip = ftpsrv
# only = ftpsrv nanodns
```

| Key | Meaning |
| :--- | :--- |
| `mode = all` | Update every installed payload. This is the default. |
| `mode = only` | Update only the payloads listed under `only`. |
| `skip = ...` | Never update these. Works in both modes and wins over `only`. |
| `only = ...` | The payloads to update in `only` mode. |

Use the catalog id of a payload, for example `ftpsrv`, `nanodns` or `elfldr`.
Separate ids with spaces or commas. `skip` and `only` may appear on several
lines, and `#` starts a comment. The log lists every id it looks at.

Everything except two payloads:

```text
mode = all
skip = ftpsrv, nanodns
```

Only these two:

```text
mode = only
only = ftpsrv nanodns
```

The updater errs on the side of doing nothing. If `mode` is neither `all` nor
`only`, or a list has more than 64 ids, or the file is larger than 16 KB, it
updates nothing and says why in the log. Unknown keys and ids with odd
characters are ignored and counted in the log.

## How it works

1. It waits a few seconds, then asks the Payload Manager for its API status.
2. It reads `config.txt` and the list of installed payloads.
3. For each payload the config allows, it asks whether a newer version exists.
   It has the catalog refreshed once per source, because the Payload Manager
   allows one refresh every two minutes.
4. If there is a newer version and the catalog could be checked, it asks the
   Payload Manager to install it. The Payload Manager downloads the file,
   verifies the checksum and replaces the old version. If anything fails, the
   old version stays. If the Payload Manager is busy, the updater waits and
   tries again, up to four times.
5. It shows a notification that lists the updated payloads and asks you to
   restart the console, and exits. It does not restart any payload itself.

Every payload is tried at most once per run. A failed update is logged and
skipped, not repeated. An updated payload uses its new version the next time
it starts.

## Log

`/data/ps5-plmgr-autoupdate/update.log`, one line per event with a UTC
timestamp:

```text
2026-12-16 13:42:15Z Payload Manager 0.6.6, API enabled
2026-12-16 13:42:15Z config /data/ps5-plmgr-autoupdate/config.txt: mode all, 0 skip, 0 only
2026-12-16 13:42:29Z ftpsrv: updated v0.21 -> v0.22
2026-12-16 13:42:29Z done: 1 updated, 0 failed
```

At 64 KB the file moves to `update.log.old`.

## What it does not do

- It does not start, stop or restart any payload.
- It does not touch the files of the Payload Manager or the autoloader. It
  uses only the Payload Manager's HTTP API.
- It does not update payloads you uploaded by hand ("local" copies). They have
  no source to update from.
- It does not update the Payload Manager. That one updates itself.
- It does not use the internet. It talks to the Payload Manager on the
  console, and the Payload Manager does the downloading.
- It does not run twice at once. A second instance exits.

## Build

Needs the [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk).

```sh
PS5_PAYLOAD_SDK=/path/to/sdk make all
```

The tests need no SDK. They run on the host with AddressSanitizer and UBSan,
and include a run of the whole program against a mock Payload Manager.

```sh
make test
```

## Support

If this saves you time, you can buy me a coffee*:

<p align="center">
  <a href="https://ko-fi.com/knutwurst"><img src="https://img.shields.io/badge/%E2%98%95%20Buy%20me%20a%20coffee-on%20Ko--fi-00BFA5?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Support me on Ko-fi" height="56"></a>
</p>

<sub>*It does not have to be a generous donation. A few cents show me who is interested in further development. So the motivation stays and I know that I am not programming for the bin ;)</sub>

## License

GNU General Public License v3.0 or later, see [LICENSE](LICENSE).

Additional terms under section 7 of the GPL apply, see [NOTICE](NOTICE).
Forks are welcome. They keep my copyright notices and the attribution below,
and they say that they are a modified version.

> ps5-plmgr-autoupdate · Copyright © 2026 Knutwurst
> https://github.com/Knutwurst/ps5-plmgr-autoupdate
