-- A bouncing logo that changes colour on every corner-ish hit.
-- author: m5puter
local x, y, dx, dy, w, h, hue
local cols
local function col(i) local t = {screen.ACCENT, screen.ACCENT2, screen.GOOD, screen.BAD, screen.rgb(255,180,0), screen.rgb(0,200,255)}; return t[(i % #t) + 1] end
function on_open() x, y, dx, dy, w, h, hue = 20, 40, 3, 2, 76, 30, 0 end
function on_key(k) if k == "back" then m5.exit(); return true end return false end
function on_tick()
  m5.animate(true)
  x = x + dx; y = y + dy
  if x <= 0 or x + w >= screen.W then dx = -dx; hue = hue + 1; x = x < 0 and 0 or screen.W - w end
  if y <= screen.TOP or y + h >= screen.H then dy = -dy; hue = hue + 1; y = y < screen.TOP and screen.TOP or screen.H - h end
end
function draw()
  screen.fill(screen.BG)
  screen.rrect(x, y, w, h, 8, col(hue))
  screen.textc(x + w / 2, y + h / 2 - 7, "m5", screen.BG, screen.BOLD)
end
