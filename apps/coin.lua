-- Coin flip. Enter or Space to flip.
-- author: m5puter
local face, spin, result
function on_open() face = 1; spin = 0; result = "" end
function on_key(k)
  if k == "enter" or k == " " then spin = 18; return true end
  if k == "back" then m5.exit(); return true end
  return false
end
function on_tick()
  if spin > 0 then
    m5.animate(true); spin = spin - 1; face = 1 - face
    if spin == 0 then result = math.random(2) == 1 and "Heads" or "Tails" end
  end
end
function draw()
  screen.fill(screen.BG)
  local cx, cy = screen.W / 2, 62
  screen.circle(cx, cy, 30, spin > 0 and screen.ACCENT2 or screen.ACCENT)
  screen.circle(cx, cy, 25, screen.BG)
  local lbl = spin > 0 and (face == 1 and "H" or "T") or (result == "Heads" and "H" or result == "Tails" and "T" or "?")
  screen.textc(cx, cy - 9, lbl, screen.TEXT, screen.BOLD)
  screen.textc(cx, screen.H - 16, spin > 0 and "flipping" or (result == "" and "Enter to flip" or result), screen.MUTED, screen.BODY)
end
