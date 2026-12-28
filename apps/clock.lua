-- A big clock face with a sweeping seconds ring.
-- author: m5puter
function draw()
  screen.fill(screen.BG)
  local t = m5.time()
  local cx, cy = 120, 74
  -- seconds ring
  local secs = t.sec
  for i = 0, 59 do
    local a = (i / 60) * 6.28318 - 1.5708
    local x = cx + math.floor(math.cos(a) * 52)
    local y = cy + math.floor(math.sin(a) * 52)
    local on = i <= secs
    screen.circle(x, y, i % 5 == 0 and 2 or 1, on and screen.ACCENT or screen.FAINT)
  end
  screen.textc(cx, 52, string.format("%02d:%02d", t.hour, t.min), screen.TEXT, screen.HUGE)
  local days = {"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"}
  screen.textc(cx, 34, days[t.wday + 1], screen.MUTED, screen.BODY)
  m5.animate(true)
end
