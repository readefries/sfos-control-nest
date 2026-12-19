#!/usr/bin/env python3
"""Manual SDM OAuth helper: prints the consent URL, exchanges the code, lists devices.

Usage:
  tools/nest_auth.py url                 # print the partnerconnections URL
  tools/nest_auth.py exchange <code|url> # exchange code (or full redirected URL) for tokens
  tools/nest_auth.py devices             # list devices (refreshes the access token)
  tools/nest_auth.py set <celsius>       # set heat setpoint on the first thermostat
"""
import glob, json, os, sys, urllib.error, urllib.parse, urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PROJECT_ID = os.environ.get("SDM_PROJECT_ID", "150865e0-b516-4d57-a26d-b524ebf73fa8")
REDIRECT = "https://www.google.com"
SCOPE = "https://www.googleapis.com/auth/sdm.service"
TOKENS = os.path.join(ROOT, ".nest_tokens.json")


def client():
    files = glob.glob(os.path.join(ROOT, "client_secret_*.json"))
    if not files:
        sys.exit("No client_secret_*.json found in " + ROOT)
    return json.load(open(files[0]))["web"]


def post(url, data):
    req = urllib.request.Request(url, urllib.parse.urlencode(data).encode())
    return call(req)


def call(req):
    try:
        with urllib.request.urlopen(req) as r:
            return json.load(r)
    except urllib.error.HTTPError as e:
        sys.exit(f"HTTP {e.code}: {e.read().decode()}")


def save(tokens):
    old = json.load(open(TOKENS)) if os.path.exists(TOKENS) else {}
    old.update(tokens)
    fd = os.open(TOKENS, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w") as f:
        json.dump(old, f, indent=1)
    return old


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else "url"
    c = client()
    if cmd == "url":
        q = urllib.parse.urlencode({
            "redirect_uri": REDIRECT, "access_type": "offline", "prompt": "consent",
            "client_id": c["client_id"], "response_type": "code", "scope": SCOPE})
        print(f"https://nestservices.google.com/partnerconnections/{PROJECT_ID}/auth?{q}")
    elif cmd == "exchange":
        arg = sys.argv[2]
        code = urllib.parse.parse_qs(urllib.parse.urlparse(arg).query).get("code", [arg])[0]
        t = post(c["token_uri"], {"client_id": c["client_id"], "client_secret": c["client_secret"],
                                  "code": code, "grant_type": "authorization_code",
                                  "redirect_uri": REDIRECT})
        save(t)
        print("Saved tokens to", TOKENS, "(refresh_token present: %s)" % ("refresh_token" in t))
    elif cmd in ("devices", "set"):
        t = json.load(open(TOKENS))
        t = save(post(c["token_uri"], {"client_id": c["client_id"], "client_secret": c["client_secret"],
                                       "refresh_token": t["refresh_token"], "grant_type": "refresh_token"}))
        auth = {"Authorization": "Bearer " + t["access_token"]}
        base = "https://smartdevicemanagement.googleapis.com/v1/"
        devices = call(urllib.request.Request(base + f"enterprises/{PROJECT_ID}/devices", headers=auth))
        if cmd == "devices":
            print(json.dumps(devices, indent=1))
            return
        dev = next(d for d in devices["devices"] if d["type"] == "sdm.devices.types.THERMOSTAT")
        body = json.dumps({"command": "sdm.devices.commands.ThermostatTemperatureSetpoint.SetHeat",
                           "params": {"heatCelsius": float(sys.argv[2])}}).encode()
        req = urllib.request.Request(base + dev["name"] + ":executeCommand", body,
                                     headers={**auth, "Content-Type": "application/json"})
        print(json.dumps(call(req), indent=1) or "OK")
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
