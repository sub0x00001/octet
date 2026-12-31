# octet

**USB controller adapters, receivers and pads on a jailbroken PS5, as extra DualSense controllers.**

octet is a payload for a jailbroken PS5. Plug a controller adapter, a wireless receiver or a wired pad into the
console, and each controller on it shows up to the system and to games as a **virtual DualSense**, up to four at
once, next to your own DualSense:

- the **8BitDo USB Wireless Adapter 2**, and through it almost **any Bluetooth controller** (DualSense, DualShock 4,
  Xbox, Switch Pro, 8BitDo, GameSir...);
- the **Xbox 360 Wireless Gaming Receiver**, with up to **four Xbox 360 controllers on one receiver**, the **Xbox
  360 Wireless Racing Wheel** included;
- the **8BitDo Ultimate 2C Wireless** on its 2.4G dongle (DInput and XInput modes);
- **wired XInput (Xbox 360) controllers** and the **Switch Pro Controller** on a USB cable.

Adapters, receivers and pads can be mixed: say a receiver with two controllers and an adapter with a third. Vibration
works in PS4 games. The console's own Bluetooth is never touched, so your DualSense stays paired. A **settings
page**, opened from a phone or a computer, shows each controller live and lets you fix controllers with the Nintendo
button layout.

octet was called **padbridge** up to 1.3.1 and **pad2c** up to 1.1.0; see [Upgrading from padbridge or
pad2c](#upgrading-from-padbridge-or-pad2c). octet is not affiliated with 8BitDo, Microsoft or Sony.

<p align="center">
  <img src="docs/images/settings-page.png" width="70%" alt="The octet settings page: the Ultimate 2C waiting on its dongle, and a controller connected through the USB Wireless Adapter 2 with the Nintendo layout on">
</p>
<p align="center"><em>The settings page: the Ultimate 2C on its dongle, and a GameSir G8 through the USB Wireless
Adapter 2 with the Nintendo layout on.</em></p>

## Compatibility

Everything below was tested on firmware **13.60**.

### At a glance

| Plugged into the console | Controllers on it | Vibration (PS4 games) | Status |
|---|---|---|---|
| [8BitDo USB Wireless Adapter 2](#through-the-8bitdo-usb-wireless-adapter-2) | 1 Bluetooth controller | ✅ PlayStation pads (XInput), Switch-type pads (Switch mode) | ✅ tested |
| [Xbox 360 Wireless Gaming Receiver](#xbox-360-wireless-receiver) (Microsoft or clone) | up to **4** Xbox 360 controllers or Racing Wheels | ✅ | ✅ tested with 4 at once |
| [8BitDo Ultimate 2C 2.4G dongle](#8bitdo-ultimate-2c-wireless-on-its-own-dongle) | 1 | ✅ in XInput mode | ✅ tested |
| Wired Xbox 360 / XInput controller | 1 | ✅ | ✅ tested (the 2C on its cable) |
| Switch Pro Controller on its cable | 1 | ✅ HD Rumble | ✅ tested |
| Mayflash MAGIC-S Pro2 (XInput) | 1 pad | as wired XInput | reported working with an Xbox 360 pad; not with the Racing Wheel (the adapter drops its reports) |

octet drives four controllers in all, whatever they come through: each controller takes a slot when it connects and
frees it when it leaves. An adapter or receiver with no controller on it takes none.

### Through the 8BitDo USB Wireless Adapter 2

[8BitDo USB Wireless Adapter 2](https://www.8bitdo.com/usb-wireless-adapter-2/), firmware 1.10. Plug it in, pair a
controller with it, switch the controller on: nothing to set on the adapter.

| Controller | How it pairs with the adapter | Result |
|---|---|---|
| DualSense | its normal pairing (Create + PS) | ✅ all buttons; vibration in XInput mode; touchpad click in DInput mode (View + Menu in XInput) |
| 8BitDo Ultimate 2C Wireless | Switch mode (Home + Y) | ✅ all buttons |
| GameSir G8 Plus Galileo | Switch mode (its only mode the adapter accepts) | ✅ with **Nintendo layout** on (it sends A/B and X/Y by label); **vibration** with the adapter in its Switch mode |
| Anything else the adapter accepts (DualShock 4, Xbox One / Series, Switch Pro, Joy-Con, Wii U Pro, 8BitDo) | | expected to work, untested: please report |

### 8BitDo Ultimate 2C Wireless on its own dongle

| Connection | Result |
|---|---|
| 2.4G dongle, DInput mode (`2dc8:301c`) | ✅ all buttons, L4/R4 as the touchpad click; no vibration (the controller only rumbles in XInput) |
| 2.4G dongle, XInput mode (`2dc8:310a`) | ✅ all buttons, **vibration** in PS4 games, View + Menu as the touchpad (the controller sends no L4/R4 in this mode) |
| USB cable (`2dc8:310a`, XInput) | ✅ as XInput mode above |

The 8BitDo Ultimate 2C **Bluetooth** Controller (the Switch edition, without a dongle) is a different product and is
not supported directly; it works through the USB Wireless Adapter 2.

The Ultimate 2C's **Star** and **Mapping** buttons never reach the console, in either mode: the controller keeps
them for its own turbo and mapping settings.

### Xbox 360 Wireless Receiver

The Xbox 360 Wireless Gaming Receiver for Windows (`045e:0719`) and its clones (`045e:02a9`, `045e:0291`). Plug it
in, pair up to four controllers with it (the receiver's button, then each controller's), switch them on: each
lights the quarter of its place on the receiver (1 to 4) once octet has it, and becomes a DualSense of its own.

| Controller | Result |
|---|---|
| Xbox 360 Wireless Controller | ✅ all buttons, **vibration** in PS4 games, View + Menu as the touchpad |
| Xbox 360 Wireless Racing Wheel | ✅ steering on the left stick, brake and gas on L2/R2, every button; vibration, no force feedback; PS5 and PS4 games, PSVR included (Driveclub VR) |

Tested with a `045e:02a9` clone receiver (issue #10): **four controllers at once** (three pads and the Racing Wheel)
in Screamer's local multiplayer, each driving its own car, and the wheel alone in PS5 and PS4 games. Four
controllers on one receiver use all four of octet's slots. Plug the receiver straight into the console: through a
Mayflash MAGIC-S Pro2 the wheel sends nothing (the adapter drops its reports).

### Vibration

**PS4 games** rumble the controller (tested: Crash Bandicoot N. Sane Trilogy). octet reads what the game asks of
the virtual DualSense (`scePadVirtualDeviceGetRemoteSetting`: the large and small motors, as on a DualShock 4) and
sends it on:

| Controller | Rumbles |
|---|---|
| Ultimate 2C on its dongle | in XInput mode (tested) |
| Xbox 360 Wireless Receiver (pad or Racing Wheel) | yes (tested; the wheel rumbles, it has no force feedback) |
| Through the USB Wireless Adapter 2, Switch-type controllers (GameSir G8 tested, Switch Pro, Joy-Con) | with the adapter in its **Switch mode** (tested) |
| Through the USB Wireless Adapter 2, PlayStation controllers (DualSense tested) | in XInput mode |

**PS5 games do not rumble** unless the option below is on: they send DualSense haptics, and the console turns even their classic rumble requests
into haptic audio before the virtual DualSense sees them. Controllers in DInput mode do not rumble either.

**PS5 games, experimental:** octet can read those haptics from the console's audio daemon (it only reads) and turn them
into rumble. It is **off by default**: turn it on at `http://<console IP>:8090/tune`, which also has its strength, feel and
test patterns. Tested on firmware **14.40** only, with one game and an 8BitDo Ultimate 3C+; on a firmware that lays its
memory out differently it stays silent. Rumble motors follow the strength and timing of the haptics, not their fine
texture. Adaptive-trigger effects become vibration too (not yet seen in a game).

### Not yet

Light bar, motion sensors, audio.

## Install

1. Plug the adapter, the receiver, the dongle or the controller's cable into a USB port of the PS5.
2. Send `octet-<version>.elf` to your payload loader (elfldr listens on port 9021), or add it to Payload
   Manager and to its autoload list, so that it starts with the console.
3. A notification says it is running, with the address of the settings page.
4. Switch the controller on and press **Home** (or PS): the console asks who is using it. For a second player, pick a
   **second user** (a game takes one controller per user). octet remembers the choice per controller and gives
   it back to that user next time, as a DualSense does.

It needs a console that already runs a payload loader; octet does not jailbreak anything itself.

## Settings page

Open **http://&lt;console IP&gt;:8090** in a browser on the same network (phone, computer, the console's own); the
address is in the notification when octet starts. For each controller:

- its name, mode (DInput or XInput), slot and the user it is given to;
- **Nintendo layout**: A/B and X/Y swapped, applied at once and kept, for controllers that send the Nintendo layout
  (A on the right), such as the GameSir G8 in Switch mode;
- its buttons, sticks and triggers, live, to check a mapping.

The page is open to the local network, without a password. Through the adapter, a setting belongs to the adapter:
it holds for whatever controller is paired with it.

## The 8BitDo USB Wireless Adapter 2

The adapter shows a different USB identity for each mode and picks its mode from the host it sees. octet answers
it as Windows does, so it settles in **XInput** by itself, and hides the keyboard and mouse the adapter adds in that
mode, so the console's Accessories list shows only the controller.

| Mode | How | Notes |
|---|---|---|
| XInput (`2dc8:3106`) | automatic | vibration in PS4 games for PlayStation controllers (DualSense tested); View + Menu as the touchpad |
| DInput (`2dc8:3105`) | hold **View + Left** (Create + Left on a DualSense) for 3 s; the light blinks twice | passes a DualSense's touchpad click |
| Switch (`057e:2009`, a Switch Pro Controller) | hold **- + L** (View + LB) for 3 s; the light blinks twice | **vibration for Switch-type controllers** (the adapter passes it on only in this mode); Capture as the touchpad; buttons by position, so a pad that sends them by label (GameSir G8) needs Nintendo layout |
| back to automatic | hold the adapter's button until its light goes off, then pair the controller again | |
| DualShock 4 (`054c:05c4`) | where it ends on a PS5 without octet's answer | does not work: it stops sending after a moment |

Pairing a DualSense with the adapter unpairs it from the console: plug it into the console with its cable and press
PS to pair it back. The adapter takes one controller at a time.

## The GameSir G8 Plus Galileo through the adapter

The G8's Bluetooth modes are Android, Switch and G-Touch; the USB Wireless Adapter 2 accepts only its **Switch**
mode. It then works in both of the adapter's modes, with two things to know:

| Adapter mode | Buttons | Vibration |
|---|---|---|
| **Switch** (hold **- + L** for 3 s) | tick **Nintendo layout** on the "Pro Controller" card of the settings page | ✅ (PS4 games) |
| XInput (automatic) | tick **Nintendo layout** on the "8BitDo USB Wireless Adapter 2" card | ❌ the adapter passes rumble in XInput to PlayStation controllers only |

- **Nintendo layout:** in Switch mode the G8 sends its buttons by their printed letter (its bottom button is "A",
  which a Switch reads as the right one), not by position. A genuine Switch Pro Controller needs no setting.
- **Weak rumble:** simple rumble motors like the G8's do not move below a certain strength, and the Switch format
  splits rumble into a low and a high band, of which such pads feel mostly the low one. In the Switch mode,
  octet sends the stronger motor to the low band and starts any rumble at about 40%, so a light request (Crash
  Bandicoot's spin asks 25%) is still felt.
- The setting is kept per card, so the G8 and a DualSense can share the adapter: the DualSense uses the adapter's
  XInput mode, without Nintendo layout.

## The Ultimate 2C's two dongle modes

The controller keeps the last mode chosen. With the controller on:

- **DInput** (the default): hold **B + Home** until it switches off, then **B + Home** again until it switches on.
- **XInput**: the same with **X + Home**.

## Button map

| Controller | DualSense |
|---|---|
| A / B / X / Y (Xbox layout) | ✕ / ○ / □ / △ (by position) |
| LB / RB / LT / RT | L1 / R1 / L2 / R2 (analog) |
| View / Menu (Back / Start, - / +) | Create / Options |
| Home / Guide | PS |
| L3 / R3 | L3 / R3 |
| Ultimate 2C L4 / R4 (DInput), DualSense touchpad (adapter, DInput) | touchpad click |
| View + Menu pressed together, on XInput controllers | touchpad click |
| Switch Pro (and the adapter's Switch mode): B / A / Y / X, L / R, ZL / ZR, - / +, Home, Capture | ✕ / ○ / □ / △ (by position), L1 / R1, L2 / R2, Create / Options, PS, touchpad click |

## Notes

- "Turn off" in the console's menu disconnects the controller from the console, as with a DualSense, and Home
  connects it again. The controller itself stays on until it goes to sleep by itself.
- Every notification reads "octet by Sub", then the controller, its mode and what happened.
- On XInput controllers, View or Menu pressed alone reaches the console 60 ms late: octet waits that long for
  the other one, so that View + Menu (the touchpad) does not open the Create menu on the way.

## Files

All in `/data/octet/` on the console:

| File | |
|---|---|
| `octet.log` | the log |
| `stop` | create it to stop octet (in rest mode it lets the controllers go and waits; it picks them up again when the console wakes) |
| `owner`, `owner.1`... | the user the controller in each slot was last given to (delete to forget) |
| `haptics.cfg` | the choices made on `/tune` |
| `config` | the settings page's choices (`swap <controller name>` for Nintendo layout) |
| `bind_user` | optional: `main`, `other` or a hexadecimal user id, to give controllers to that user at once |

## Upgrading from padbridge or pad2c

octet 2.0.0 is padbridge renamed, and padbridge 1.2.0 was pad2c renamed: same payload, same controllers, a name of
its own. On its first start octet asks a running padbridge or pad2c to stop and moves its folder (`/data/padbridge`,
or `/data/pad2c` on an older install) to `/data/octet`, remembered users, settings and log included. Then, in Payload
Manager's autoload list, replace `padbridge-<version>.elf` (or `pad2c-<version>.elf`) with `octet-<version>.elf`.

The probe is now `octet-probe.elf` and writes `/data/octet/probe.log`; notifications read "octet by Sub". The
GitHub repository moved too; the old address redirects to the new one.

## FAQ

**Which adapter should I get?** For Bluetooth controllers (DualSense, DualShock 4, Xbox One / Series, Switch Pro,
8BitDo, GameSir...), the **8BitDo USB Wireless Adapter 2**: one controller per adapter. For Xbox 360 wireless
controllers or the Racing Wheel, an **Xbox 360 Wireless Gaming Receiver**, Microsoft's (`045e:0719`) or a clone
(`045e:02a9`, tested): up to four controllers on one receiver. You can plug in several and mix them.

**How many controllers at once?** Four, on top of your own DualSense, through any mix of adapters, receivers and
cables.

**Can I use a non-Sony controller on a PS5?** Not on a stock PS5: it only accepts its own and a few licensed
controllers. On a jailbroken PS5, octet makes them appear as DualSense controllers.

**Does it work in games, or only in the menus?** In games too. Give each controller its own console user (the console
asks when you press Home) and it is player 2, 3 or 4, like another DualSense.

**Do I lose my DualSense?** No. Both work at the same time; octet does not use the console's Bluetooth. (Pairing
the DualSense itself with the USB Wireless Adapter 2 is your choice; see above.)

**A/B and X/Y are swapped on my controller.** Tick **Nintendo layout** for it on the settings page.

**My controller does nothing.** `/data/octet/octet.log` lists every USB device plugged in that octet does
not read, with its id and name: a controller in another mode (Switch, DS4) shows up there.

**My controller is not listed.** Run `octet-probe.elf` with it plugged in and open an issue with
`/data/octet/probe.log` (the issue template says what to include).

## How it works

- `src/usbpad.c` opens each controller's `/dev/ugenB.A` node and reads its interrupt IN endpoint, up to four, each
  its own virtual DualSense. New devices are looked for every 100 ms. The console's own HID driver holds the
  interface but ignores the device. The internal Bluetooth chip (`ugen0.2`) is never touched.
- `src/usbdesc.c` picks the interface from the USB descriptor: XInput (`ff/5d/01`) from any vendor first, then an
  Xbox 360 Wireless Receiver (`ff/5d/81`, one interface per controller), then a Switch Pro Controller (`057e:2009`),
  then an 8BitDo HID interface, never a keyboard. `src/map8bitdo.c` (8BitDo
  DInput report 1), `src/mapxinput.c` (Xbox 360 report) and `src/mapswitch.c` (Switch Pro report 0x30) turn the
  reports into DualSense buttons.
- A Switch Pro Controller gets the USB handshake (80 02, 80 03, 80 02, 80 04) and its subcommands (full reports,
  vibration, player light) at connection; without them it keeps enumerating again. Its rumble is HD Rumble, encoded
  as SDL does and sent again every 50 ms while on.
- Rumble: `scePadVirtualDeviceGetRemoteSetting` is read every 16 ms per virtual pad (motors at [3] and [4]).
- PS5 haptics (`src/haptics.c`, `src/hapticmap.c`): `orbis_audiod` keeps `0x20000`-byte rings that start with their size and
  write position. The haptic one holds 528-byte blocks, one every 5.33 ms: four device ids (the virtual pads', `-1` for
  none), then 32 floats for each, of which 16 are samples. octet finds the ring by that layout, not by an address, and
  reads it with `mdbg_copyout` from the main loop: that call changes the process's credentials for a moment, as
  `ps5_vpad.c` does, so it must not run on another thread. The idea of reading the haptics there is from
  [cemitoc's OmniPad CE fork](https://github.com/cemitoc/OmniPad-CE) (GPL-3.0), as are the trigger effects' modes.
- XInput devices get what Windows sends first (the Microsoft OS string and the XUSB vendor request, then the LED):
  the USB Wireless Adapter 2 keeps XInput when its host answers like that. A boot keyboard or mouse beside the pad is
  detached from the console's driver.
- An Xbox 360 Wireless Receiver stays open while plugged in, reading its four controller interfaces on one node; each
  controller that joins (08 80) becomes a pad of its own and gets its light, each that leaves (08 00) ends its pad.
- When a controller sleeps or switches off, the dongle or adapter enumerates again ("IDLE") and the open device ends.
- `src/ps5_vpad.c` creates the virtual DualSense (`scePadVirtualDevice*`), finds its device id in the kernel log,
  gives it to a user (`sceMbusBindDeviceWithUserId`) and feeds it. It follows the kernel log while running: the
  console's choice of user is remembered, and its "turn off" (`sceMbusDisconnectDevice`) removes the virtual pad.
- `src/web.c` serves the settings page without ever blocking the controllers; `src/config.c` keeps its choices.
- `src/probe.c` is a read-only diagnostic payload: it dumps the USB descriptors, names and reports of whatever is
  plugged in. Useful to add support for another controller.

## Build

Needs [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) and clang, lld and llvm. `tools/setup-wsl.sh`
(Linux or WSL) or `tools/setup-macos.sh` (Homebrew) installs them and writes `~/.ps5sdk`:

```
. ~/.ps5sdk
make test     # button maps, interface choice, settings, status JSON, on the PC
make          # dist/octet-<version>.elf and dist/octet-probe.elf
```

## Credits

- The virtual DualSense code (`ps5_vpad.c`) and the helpers `log.c`, `util.c`, `lock.c`, `ps5_power.c` and `pad.h`
  come from **AnyPad PS5** by **@elmonomalvad0** (sinfiltros), GPL-3.0-or-later, adapted here.
- [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) by John Törnblom.
- The Switch Pro Controller's USB protocol and HD Rumble: [dekuNukem's Nintendo Switch reverse engineering
  notes](https://github.com/dekuNukem/Nintendo_Switch_Reverse_Engineering), and [SDL](https://github.com/libsdl-org/SDL)'s
  HIDAPI Switch driver, whose rumble tables `src/mapswitch.c` uses (zlib licence).
- [Control4Free](https://github.com/MoHadiShibli/Control4Free) (GPL-3.0), whose notes showed that
  `scePadVirtualDeviceGetRemoteSetting` returns what a game asks of a virtual pad.

## Licence

GPL-3.0-or-later. See [LICENSE](LICENSE).

No Sony code, keys or firmware are part of this project. octet does not jailbreak anything: it needs a console
that already runs a payload loader.
