# Nest Control

Native Google Nest thermostat app for Sailfish OS. Work in progress.

Talks to the thermostat through Google's
[Smart Device Management API](https://developers.google.com/nest/device-access): room temperature
and humidity, the setpoint (a dial, buttons, or the cover's −/+), heating on and off, and eco. The
API only pushes changes through Pub/Sub, so the app polls: every minute while it's in front, every
five while only the cover shows.

## What you need from Google

Everyone needs their own:

1. **Device Access project** at <https://console.nest.google.com/device-access> (one-time US$5),
   with a personal Google account (Workspace accounts can't).
2. **Google Cloud project** with the *Smart Device Management API* enabled, and an **OAuth client**
   of type *Web application* with these authorized redirect URIs:
   - `http://127.0.0.1:8765/` (the app)
   - `https://www.google.com` (for `tools/nest_auth.py`)
3. The OAuth client's ID entered in the Device Access project.
4. The consent screen (Google Auth Platform → Audience) **In production**. In *Testing*, refresh
   tokens expire after 7 days. Unverified is fine; Google warns once while signing in.

In the app: enter the Device Access project ID, and the client ID and secret, or put the
`client_secret_*.json` from Google Cloud in Downloads and pick it up from there. *Sign in with
Google* opens the browser on Nest's consent page; pick the thermostat there. Google then sends the
browser back to `127.0.0.1:8765`, where the app is listening. If the browser can't get there, copy
the address it ended on into the app.

## Layout

| Path    | What |
|---------|------|
| `core/` | Static library, Qt Core/Network only, so it's testable on its own. |
| `app/`  | `harbour-nestcontrol`, the Silica UI. Sailjail permissions: `Internet`, `Downloads`. |
| `tests/`| Qt Test suite for `core`, against a pretend Google (`tests/common/fakegoogle.h`) and a TLS server that wants a client certificate (`fakemtls.h`, with throwaway keys from `mtls/generate.sh`). |
| `tools/nest_auth.py` | Signs in and talks to the API from the command line, to try things out. |

What's in `core/`:

- `NestAuth`: OAuth. Builds the partner connection URL, catches the redirect on a loopback
  listener (or takes the pasted address), exchanges the code, and hands out access tokens,
  refreshing them when needed. `invalid_grant` on refresh means signed out.
- `NestClient`: what QML sees as `nest`. Keeps credentials and the refresh token in settings,
  finds the first thermostat shared with the app, polls it, and sends commands. Changes show
  right away and are held for a while after the command, since the API reports the old value for
  a moment; a dragged setpoint is sent once it stops moving. A 401 gets a new token and one retry.
- `ScheduleClient`: what QML sees as `sched`, the schedules of the nest-schedules daemon.
- `ClientCert`: the client certificate (mutual TLS) for the server in front of that daemon, imported
  from a `.p12` in Downloads, so that schedules work away from home without a VPN. Google never
  gets to see it.
- `NestHttp`: reads Google's two error shapes, and a timeout Qt 5.6 doesn't have.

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
