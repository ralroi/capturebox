# Remote access via Tailscale (recommended)

This gives you full access to the CaptureBox dashboard from anywhere — during
a game on location, or checking in from home — without opening any port on
your router and without needing HTTPS certificates or a login system.

Tailscale creates a private network between your devices. Only devices you
approve can join it. Nothing is exposed to the public internet.

## Step 1 — Install Tailscale on the Pi

```bash
curl -fsSL https://tailscale.com/install.sh | sh
sudo tailscale up
```

This prints a URL. Open it in a browser and log in (Google, GitHub, or
Microsoft account — your choice) to link the Pi to your Tailscale account.

## Step 2 — Install Tailscale on your phone and laptop

- iPhone/Android: install "Tailscale" from the App Store / Play Store
- Mac/Windows: download from `tailscale.com/download`

Log in with the same account you used for the Pi.

## Step 3 — Find the Pi's Tailscale address

```bash
tailscale ip -4
```

This gives an address like `100.x.x.x` — this address works from anywhere,
as long as both your phone/laptop and the Pi have Tailscale running.

## Step 4 — Access the dashboard

From your phone or laptop, with Tailscale connected:

```
http://100.x.x.x:5000
```

Works exactly like being on your home WiFi — full access to all pages,
game control, box settings, everything.

## Step 5 — Optional: give it a name instead of a number

In the Tailscale admin console (`login.tailscale.com/admin/machines`),
you can rename the Pi's machine entry, and enable "MagicDNS" so you can
reach it at something like `http://capturebox:5000` instead of the number.

## What this does NOT do

Tailscale does not expose anything to the public internet. If you want
players (who are not on your Tailscale network) to see a live scoreboard
from their own phones over mobile data, use the separate public leaderboard
page described in `docs/public_leaderboard.md` instead — that is the one
piece meant to be public.
