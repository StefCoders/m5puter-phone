-- Pong. Up/Down move your paddle. First to 5.
-- author: m5puter
local ph = 32
local py, ey, bx, by, vx, vy, ps, es
local function serve(d) bx = screen.W / 2; by = screen.H / 2; vx = d * 2.6; vy = (math.random() - 0.5) * 3.4 end
function on_open() py = screen.H / 2; ey = py; ps = 0; es = 0; serve(1) end
function on_key(k)
  if k == "up" then py = py - 15; return true end
  if k == "down" then py = py + 15; return true end
  if k == "back" then m5.exit(); return true end
  return false
end
function on_tick()
  m5.animate(true)
  local top = screen.TOP
  py = math.max(top + ph / 2, math.min(screen.H - ph / 2, py))
  bx = bx + vx; by = by + vy
  if by < top + 3 or by > screen.H - 3 then vy = -vy end
  if bx < 15 and math.abs(by - py) < ph / 2 then vx = math.abs(vx); vy = vy + (by - py) * 0.05 end
  if bx > screen.W - 15 and math.abs(by - ey) < ph / 2 then vx = -math.abs(vx); vy = vy + (by - ey) * 0.05 end
  ey = ey + (by - ey) * 0.08
  ey = math.max(top + ph / 2, math.min(screen.H - ph / 2, ey))
  if bx < 0 then es = es + 1; serve(1) end
  if bx > screen.W then ps = ps + 1; serve(-1) end
end
function draw()
  screen.fill(screen.BG)
  screen.rect(10, py - ph / 2, 4, ph, screen.ACCENT)
  screen.rect(screen.W - 14, ey - ph / 2, 4, ph, screen.TEXT)
  screen.circle(bx, by, 3, screen.TEXT)
  screen.textc(screen.W / 2, screen.TOP + 2, ps .. "  :  " .. es, screen.MUTED, screen.SMALL)
end
