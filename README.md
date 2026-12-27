# Nest Control

Native Google Nest thermostat app for Sailfish OS and the Linux desktop. Work in progress.

Shows and controls the thermostat (room temperature and humidity, the setpoint with a dial, buttons or
the cover's −/+, heating on and off, eco) and edits its heating schedules.

It does so through a service of your own,
[nest-schedules](https://github.com/readefries/go-control-nest), which holds the Google account, talks
to Google's Smart Device Management API and runs the schedules. The app knows nothing about Google. It
asks the service every minute while it's in front, every five in the background.

## Setting up

1. Run the service; its README says what you need from Google. `tools/nest_auth.py` here does the
   one-time sign in.
2. In the app: its address and the `api_token` from its configuration.
3. To use it away from home without a VPN: have the server in front of the service ask for a client
   certificate, and import the `.p12` in the app's settings (on the phone, put it in Downloads first).

## Layout

| Path    | What |
|---------|------|
| `core/` | Static library, Qt Core/Network only, so it's testable on its own. |
| `app/`  | `harbour-nestcontrol`, the Silica UI. Sailjail permissions: `Internet`, `Downloads`. |
| `desktop/`| `nestcontrol`, the Kirigami UI for the desktop. Shares `format.js` with the phone. |
| `flatpak/`| The desktop app's Flatpak manifest. |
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

Sailfish OS ships Qt 5.6: don't use newer Qt APIs. The desktop builds the same core with Qt 6, so it has
to compile with both.

## Building

As in the other projects, with the Sailfish SDK (run from `/home/...`, not `/var/home/...`):

```sh
mkdir -p build-aarch64 && cd build-aarch64
sfdk -c target=SailfishOS-5.1.0.11-aarch64 build ..     # tests run in %check
```

`scripts/deploy.sh [ssh-host]` builds (in the `sailfish-sdk` distrobox when run from the host)
and copies the RPM to the phone.

### Desktop

`harbour-nestcontrol.pro` builds the desktop app instead of the Silica one where there's no Sailfish SDK
and Qt 6 is. `scripts/flatpak.sh` builds it as a Flatpak (tests included) and installs it for this user;
its header says what that needs once. Then:

```sh
flatpak run nl.readefries.NestControl
```

The Flatpak has no access to your files: a certificate comes in through the desktop's own
file chooser. Settings, among them the API token, are in `~/.var/app/nl.readefries.NestControl/`.

## tools/nest_auth.py

With the `client_secret_*.json` in the repository root (ignored by git):

```sh
tools/nest_auth.py url                 # the consent URL; open it, end on https://www.google.com/?code=...
tools/nest_auth.py exchange '<that address>'
tools/nest_auth.py devices
tools/nest_auth.py set 19.5
```

Tokens go to `.nest_tokens.json` (mode 600, ignored by git).
