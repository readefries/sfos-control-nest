# Nest Control

Native Google Nest thermostat app for Sailfish OS. Work in progress.

Shows and controls the thermostat (room temperature and humidity, the setpoint with a dial, buttons or
the cover's −/+, heating on and off, eco) and edits its heating schedules.

It does so through a service of your own,
[nest-schedules](https://codeberg.org/readefries/nest-schedules), which holds the Google account, talks
to Google's Smart Device Management API and runs the schedules. The app knows nothing about Google. It
asks the service every minute while it's in front, every five while only the cover shows.

## Setting up

1. Run the service; its README says what you need from Google. `tools/nest_auth.py` here does the
   one-time sign in.
2. In the app: its address and the `api_token` from its configuration.
3. To use it away from home without a VPN: have the server in front of the service ask for a client
   certificate, put the `.p12` in Downloads and import it in the app's settings.

## Layout

| Path    | What |
|---------|------|
| `core/` | Static library, Qt Core/Network only, so it's testable on its own. |
| `app/`  | `harbour-nestcontrol`, the Silica UI. Sailjail permissions: `Internet`, `Downloads`. |
| `tests/`| Qt Test suite for `core`, against a pretend service (`tests/common/fakeservice.h`) and a TLS server that wants a client certificate (`fakemtls.h`, with throwaway keys from `mtls/generate.sh`). |
| `tools/nest_auth.py` | Signs in with Google for the service, and talks to the API from the command line. |

What's in `core/`:

- `Service`: what QML sees as `service`. Address, API token and client certificate, and every request.
- `ClientCert`: the client certificate (mutual TLS), imported from a `.p12`. Only the service's server
  gets to see it.
- `NestClient`: what QML sees as `nest`, the thermostat. Changes show right away and are held for a
  while after the command, since Google reports the old value for a moment; a dragged setpoint is
  sent once it stops moving.
- `ScheduleClient`: what QML sees as `sched`, the schedules.

Sailfish OS ships Qt 5.6: don't use newer Qt APIs.

## Building

As in the other projects, with the Sailfish SDK (run from `/home/...`, not `/var/home/...`):

```sh
mkdir -p build-aarch64 && cd build-aarch64
sfdk -c target=SailfishOS-5.1.0.11-aarch64 build ..     # tests run in %check
```

`scripts/deploy.sh [ssh-host]` builds (in the `sailfish-sdk` distrobox when run from the host)
and copies the RPM to the phone.

## tools/nest_auth.py

With the `client_secret_*.json` in the repository root (ignored by git):

```sh
tools/nest_auth.py url                 # the consent URL; open it, end on https://www.google.com/?code=...
tools/nest_auth.py exchange '<that address>'
tools/nest_auth.py devices
tools/nest_auth.py set 19.5
```

Tokens go to `.nest_tokens.json` (mode 600, ignored by git).
