# ps5-plmgr-autoupdate

A PS5 payload that updates the other payloads installed in the
[PS5 Payload Manager](https://github.com/itsPLK/ps5-payload-manager). Put it
last in the Payload Manager's autoload list. On each start it checks every
installed payload, installs the updates it finds, writes a log and exits.

It talks to the Payload Manager only through its
[Payload API](https://github.com/itsPLK/pldmgr/blob/main/PAYLOAD_API.md)
(Payload Manager 0.6.5 or newer, API enabled, which is the default). The
checksum check and the install are done by the Payload Manager, the same as
with its Update button. If an update fails, the old version stays.

## Install

1. In the Payload Manager, add this custom source:

   ```text
   https://github.com/Knutwurst/ps5-plmgr-autoupdate/releases/latest/download/payloads.json
   ```

2. Install "Payload Updater" from that source.
3. Run it once by hand and read the log (see below).
4. Add it to the end of the autoload list. Put a delay entry in front of it
   if other payloads need time to start first. The updater itself waits 10
   seconds, and up to a minute more for the Payload Manager to answer.

## What it does

1. Asks the Payload Manager for the API status. If the API is off or does not
   answer, it logs that and exits.
2. Reads the list of installed payloads.
3. For each one it asks for the update status. It refreshes the catalog once
   per source, because the Payload Manager limits refreshes to one per two
   minutes.
4. If a newer version exists and the catalog could be checked, it asks the
   Payload Manager to install it. If the Payload Manager is busy, it waits and
   tries again, up to four times.
5. Shows one notification and exits.

Every payload is tried at most once per run. A failed update is logged and
skipped, never repeated. An update only takes effect the next time that
payload starts.

## Skip list

`/data/ps5-plmgr-autoupdate/skip.txt` lists catalog ids that must not be
updated automatically, one per line. `#` starts a comment.

```text
# review these myself
kstuff-ng
```

The catalog id is the id of the payload's entry in its source, for example
`kstuff-ng` or `onionhen`. The file is created with an example comment on the
first run. Edit it over FTP or any other way you reach `/data`. A change
applies on the next run.

## Log

`/data/ps5-plmgr-autoupdate/update.log`, one line per event with a UTC
timestamp. At 64 KB it moves to `update.log.old`.

## What it never does

- Start, stop or restart a payload.
- Touch the Payload Manager's own files or the autoloader directories. It
  uses only the HTTP API.
- Update the Payload Manager itself. That one updates itself.
- Update payloads you uploaded by hand ("local" copies). They have no source
  to update from.
- Send anything to the internet. It only talks to the Payload Manager on the
  console. The Payload Manager does the downloads.
- Run twice at once. A second instance exits.

## Build

Needs the [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk).

```sh
PS5_PAYLOAD_SDK=/path/to/sdk make all
```

Tests run on the host with AddressSanitizer and UBSan, without the SDK:

```sh
make test
```

## License

GPL-3.0-or-later.
