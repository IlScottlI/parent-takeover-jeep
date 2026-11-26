---
title: "TP-009: Bench web dashboard on the laptop and an offline phone"
summary: Start the bench service, open the local dashboard on the laptop and on an Android phone over a laptop hotspot with no internet, and prove the same live state on all three interfaces, read-only by default, one commissioning holder at a time, refusals, link loss and recovery; bench only, software only.
category: Test Procedures
audience: Developers
tags: [testing, procedure, bench, dashboard, android, offline, calibration]
order: 9
---

# TP-009: Bench web dashboard on the laptop and an offline phone

**Status:** Authorized by the owner 2026-11-18 ("No additional approval is needed for software-only changes that don't
introduce actuation or alter hardware wiring"). Software only: no board is flashed; B1 keeps `7d4ec6f` and the
CrowPanel keeps `cee08da`. **Feature:** [Feature 006](../features/006-bench-web-dashboard.md). **Level:** Bench, no
actuator.

## Purpose

Watch the steering potentiometer move simultaneously on the CrowPanel, the laptop's browser and an Android phone with
no internet, and calibrate from any one of them at a time.

## Setup

| Item | State |
| --- | --- |
| B1 and CrowPanel | As in [TP-008](TP-008-touchscreen-steering-calibration.md): kit B10K on GPIO1, both on the laptop's USB |
| Laptop | Runs the bench service (`tools/bench/bench.sh`), dashboard on port 8094 |
| Phone | Android, Chrome; no app installed; mobile data may stay off |
| Servo, motors, motor controller, battery | None connected or nearby |

## Connecting

### Start the bench service (every session)

From the repository root on the laptop:

```bash
bash tools/bench/bench.sh start     # finds B1 and the CrowPanel, starts the service in the background
bash tools/bench/bench.sh status    # live summary and the dashboard addresses
bash tools/bench/bench.sh stop      # when done
```

If it reports no access to a port (after any replug while the udev rule is not installed), run the `sudo setfacl`
line it prints, then `start` again. The service keeps the saved calibration in
`~/.local/share/powerwheels-bench/steering-calibration.json`, so stopping or restarting it loses nothing.

### Laptop

Open `http://localhost:8094` in any browser.

### Allow the phone through the laptop's firewall (once)

The laptop's firewall (ufw) drops incoming connections. Allow only the dashboard port, only from the hotspot and the
home network (`bench.sh urls` prints these lines with the current subnet):

```bash
sudo ufw allow from 10.42.0.0/24 to any port 8094 proto tcp
sudo ufw allow from <home subnet, as bench.sh urls prints it> to any port 8094 proto tcp
```

### Android phone with no internet: the laptop's hotspot

1. On the laptop: `bash tools/bench/hotspot.sh up`. It prints the Wi-Fi network (`PW-BENCH`) and its password, which
   is generated once and kept in `~/.config/powerwheels-bench/hotspot.env`. The laptop leaves its usual Wi-Fi (and
   has no internet or tailnet over Wi-Fi) until `bash tools/bench/hotspot.sh down`.
2. On the phone: Settings, Network and internet, Wi-Fi; choose `PW-BENCH`, enter the password. When Android says the
   network has no internet access, choose to stay connected. If the page later fails to load, turn off "Switch to
   mobile data automatically" (or mobile data) so the phone keeps using the hotspot.
3. In Chrome on the phone: `http://10.42.0.1:8094`. The laptop is always 10.42.0.1 on its hotspot.
4. Optional: Chrome menu, Add to Home screen, gives a "Steering Bench" icon that opens the same address.

### Android phone on the home network

Both on the home Wi-Fi: open the laptop's local address that `bench.sh urls` prints (the router may
change it).

## Preconditions

- [ ] `python3 -m unittest discover -s test` passes, including the dashboard's integration tests.
- [ ] No actuator, motor, motor controller or vehicle battery is connected.

## Steps

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| 1 | `bash tools/bench/bench.sh start` | Started; B1, CrowPanel and the addresses printed; saved profile restored | |
| 2 | Laptop browser at `http://localhost:8094` | BENCH ONLY badge; LIVE; READ-ONLY; upper sensor position and raw match the CrowPanel; lower NOT INSTALLED | |
| 3 | Phone joins the hotspot and opens `http://10.42.0.1:8094` | Same as step 2, with no internet on the phone | |
| 4 | Turn the knob slowly through its range | The same position moves on the CrowPanel, the laptop and the phone together | |
| 5 | On the phone, look at the calibration buttons | Disabled; "Read-only. Enter bench commissioning mode to calibrate." | |
| 6 | On the phone, Enter bench commissioning, confirm | Phone: COMMISSIONING (this device). Laptop: READ-ONLY, held by the phone's name | |
| 7 | On the CrowPanel, tap a capture button | REFUSED: controls held by the phone in a browser | |
| 8 | On the phone, turn the knob and tap FULL LEFT while it moves | REFUSED: signal MOVING; the activity list on the laptop shows it too | |
| 9 | On the phone, recapture one point held still; SAVE | Captured; saved profile #n on the phone, the laptop and the CrowPanel | |
| 10 | On the laptop, try to enter commissioning | Refused: held by the phone | |
| 11 | Lock the phone for 20 s | The phone's commissioning ends (stopped responding); the laptop shows controls free | |
| 12 | Tap a capture on the CrowPanel within 30 s, then try to enter commissioning on the laptop | CrowPanel answered; laptop refused until 30 s after the CrowPanel was used | |
| 13 | Unplug B1's USB for 10 s, replug (run the `setfacl` line if access is lost) | All three show NO DATA from B1, then LIVE again with the same calibration | |
| 14 | `bench.sh stop`, wait 5 s, `bench.sh start` | Browsers show NO DATA - SERVICE and the red banner, then recover by themselves; the CrowPanel shows its stale strip, then recovers | |
| 15 | `bash tools/bench/hotspot.sh down` | Laptop back on its Wi-Fi | |

## Abort

Stop the service (`bench.sh stop`) and record what happened if any interface shows a position the knob does not
match, a capture is made that was not requested, or two interfaces can calibrate at once.

## Evidence

Bridge logs in `~/bench-logs/<date>-bench/`; the activity list on the dashboard; the calibration history. Record the
run below and in the [Feature 006 progress log](../progress/006-bench-web-dashboard.md).

## Run record

Automated checks: see the Feature 006 progress log.

**2026-11-18 to 2026-11-19, partial, informal.** The owner added the firewall rule and opened the dashboard on an
Android phone over the home Wi-Fi (the phone reached the service at
2026-11-18 20:40),
alongside the laptop and the CrowPanel, and reported on 2026-11-19 that it is "working great". The log shows the knob
swept through both ends and the middle at 16:51 on 2026-11-19 with the saved profile (-100.9 % to +99.9 %). Steps 1, 2
and 4 are consistent with that report; the individual steps were not recorded one by one, and steps 3 (hotspot, no
internet) and 5 to 15 are not run.
