# m5puter apps

Community Lua apps for [m5puter-phone](https://github.com/StefCoders/m5puter-phone).
Open the **Apps** app on the device, press **Tab** to reach the store, and install
over Wi-Fi - or drop `.lua` files straight into an `/apps` folder on the card.

## Make an app

One `.lua` file. All functions are optional except `draw`:

```lua
-- First comment line = the store description.
-- author: yourname
function on_open()  end           -- once, when the app starts
function on_close() end           -- once, when it exits
function on_tick()  end           -- ~30x/sec; put game logic and state changes here
function on_key(k)  return false end  -- a key; return true if you handled it
function draw()                   -- paint the screen; called in horizontal strips,
  screen.fill(screen.BG)          -- so it MUST be pure - never change state here
  screen.textc(120, 60, "Hello", screen.TEXT, screen.BOLD)
end
```

Keep all state changes in `on_tick`/`on_key`; `draw` only reads. Call
`m5.animate(true)` in `on_tick` for smooth animation.

### `screen` (240 x 135), coordinates may be fractional
`screen.fill(c)` · `screen.rect(x,y,w,h,c)` · `screen.rrect(x,y,w,h,r,c)` ·
`screen.circle(x,y,r,c)` · `screen.gradient(x,y,w,h,r,c1,c2)` ·
`screen.text(x,y,s,c,font)` (left) · `screen.textc(cx,y,s,c,font)` (centred) ·
`screen.width(s,font)` · `screen.rgb(r,g,b)` · `screen.mix(c1,c2,percent)`.
Sizes: `screen.W`, `screen.H`, `screen.TOP`.
Fonts: `screen.SMALL`, `screen.BODY`, `screen.BOLD`, `screen.HUGE`.
Note: **HUGE only has digits, `:` and `-`** - use BOLD for letters.
Colours (follow the theme): `screen.BG`, `screen.SURFACE`, `screen.RAISED`,
`screen.TEXT`, `screen.MUTED`, `screen.FAINT`, `screen.ACCENT`, `screen.ACCENT2`,
`screen.GOOD`, `screen.BAD`.

### `m5`
`m5.millis()` · `m5.epoch()` · `m5.clock()` → `"13:40"` ·
`m5.time()` → `{hour,min,sec,wday,day,month,year}` · `m5.battery()` → `0..100` ·
`m5.toast(msg)` · `m5.animate(on)` · `m5.exit()` ·
`m5.save(key,value)` / `m5.load(key)` → persistent per-app strings.

Keys in `on_key`: `"up" "down" "left" "right" "enter" "back" " "` and printable
characters like `"a"`, `"1"`. Return `true` to consume a key; `"back"` exits if you
don't. The runtime is sandboxed Lua 5.4 (base/table/string/math/utf8 only - no file,
network or OS access), so apps are safe to install.

## Add yours to the store

Drop your `.lua` in, add an entry to `catalog.json`, open a PR:

```json
{ "name": "My App", "file": "myapp.lua", "author": "you", "desc": "what it does" }
```
