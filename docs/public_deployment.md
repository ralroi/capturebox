# Making the full dashboard public (not recommended without a login system)

This document is for the scenario where you decide the whole dashboard
(not just the read-only leaderboard) should be reachable from the public
internet — for example, so remote friends can watch and use game control
tools together with you.

**Do this only after adding a login system.** Without one, anyone on the
internet can start/stop your game, reset cards, or change box settings.

## 1 — Add authentication

Simplest option: Flask-Login with a single admin account.

```bash
pip install flask-login
```

Add a login page, store a hashed password (never plain text) using
`werkzeug.security.generate_password_hash`, and wrap every dashboard
route (`/boxes`, `/settings`, `/game`, `/cards`, `/nfc`, `/usage`) with
`@login_required`. Leave only `/public` and `/api/v1/public_leaderboard`
open.

## 2 — Reverse proxy with HTTPS

Install nginx and Certbot:

```bash
sudo apt install nginx certbot python3-certbot-nginx -y
```

Create `/etc/nginx/sites-available/capturebox`:

```nginx
server {
    listen 80;
    server_name yourdomain.duckdns.org;

    location / {
        proxy_pass http://127.0.0.1:5000;
        proxy_set_header Host $host;
        proxy_set_header X-Real-IP $remote_addr;
    }
}
```

```bash
sudo ln -s /etc/nginx/sites-available/capturebox /etc/nginx/sites-enabled/
sudo nginx -t
sudo systemctl restart nginx
sudo certbot --nginx -d yourdomain.duckdns.org
```

Certbot automatically sets up HTTPS and renews the certificate.

## 3 — Dynamic DNS (so your address doesn't change)

Use a free service like DuckDNS (duckdns.org) to get a domain name
that always points at your home IP, even if your ISP changes it.

## 4 — Port forwarding on your router

Forward external port 443 (HTTPS) to the Pi's internal IP, port 443
(nginx listens there once configured for HTTPS).

## 5 — Rate limiting

```bash
pip install flask-limiter
```

```python
from flask_limiter import Limiter
from flask_limiter.util import get_remote_address

limiter = Limiter(get_remote_address, app=app, default_limits=["100 per hour"])

@app.route('/api/v1/checkin', methods=['POST'])
@limiter.limit("30 per minute")
def api_checkin():
    ...
```

## Summary of what's required before going fully public

- [ ] Login system on every admin route
- [ ] HTTPS via reverse proxy + Certbot
- [ ] Dynamic DNS or fixed IP
- [ ] Router port forwarding
- [ ] Rate limiting on the API
- [ ] Regular apt update and apt upgrade on the Pi to patch security issues

This is a meaningful amount of extra setup and ongoing maintenance. For
most CaptureBox use cases, Tailscale (see tailscale_setup.md) plus the
public read-only leaderboard is enough and avoids all of the above.
