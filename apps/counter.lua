-- Tally counter. Up/Enter +1, Down -1, R resets. It remembers between visits.
-- author: m5puter
local n
function on_open() n = tonumber(m5.load("count")) or 0 end
function on_key(k)
  if k == "up" or k == "enter" or k == " " then n = n + 1; m5.save("count", tostring(n)); return true end
  if k == "down" then n = n - 1; m5.save("count", tostring(n)); return true end
  if k == "r" then n = 0; m5.save("count", "0"); return true end
  if k == "back" then m5.exit(); return true end
  return false
end
function draw()
  screen.fill(screen.BG)
  screen.textc(screen.W / 2, 40, tostring(n), screen.TEXT, screen.HUGE)
  screen.textc(screen.W / 2, screen.H - 16, "Up +1   Down -1   R reset", screen.FAINT, screen.SMALL)
end
