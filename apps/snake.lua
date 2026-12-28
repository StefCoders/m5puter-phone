-- Snake. Arrow keys or WASD to steer, Enter to restart.
-- author: m5puter
local cell = 9
local cols, rows, ox, oy, sx, sy, dx, dy, tail, grow, ax, ay, dead, score, last
local function place() ax = math.random(0, cols - 1); ay = math.random(0, rows - 1) end
local function reset()
  cols = math.floor(screen.W / cell)
  rows = math.floor((screen.H - screen.TOP - 14) / cell)
  ox = math.floor((screen.W - cols * cell) / 2)
  oy = screen.TOP + 14
  sx = math.floor(cols / 2); sy = math.floor(rows / 2)
  dx, dy, tail, grow, dead, score, last = 1, 0, {}, 4, false, 0, 0
  place()
end
function on_open() reset() end
function on_key(k)
  if (k == "up" or k == "w") and dy == 0 then dx, dy = 0, -1; return true end
  if (k == "down" or k == "s") and dy == 0 then dx, dy = 0, 1; return true end
  if (k == "left" or k == "a") and dx == 0 then dx, dy = -1, 0; return true end
  if (k == "right" or k == "d") and dx == 0 then dx, dy = 1, 0; return true end
  if k == "enter" then reset(); return true end
  if k == "back" then m5.exit(); return true end
  return false
end
function on_tick()
  m5.animate(true)
  local now = m5.millis()
  if dead or now - last < 110 then return end
  last = now
  table.insert(tail, 1, { sx, sy })
  if grow > 0 then grow = grow - 1 else table.remove(tail) end
  sx, sy = sx + dx, sy + dy
  if sx < 0 or sy < 0 or sx >= cols or sy >= rows then dead = true; return end
  for _, t in ipairs(tail) do if t[1] == sx and t[2] == sy then dead = true end end
  if sx == ax and sy == ay then score = score + 1; grow = grow + 2; place() end
end
function draw()
  screen.fill(screen.BG)
  screen.text(6, screen.TOP + 2, "Score " .. (score or 0), screen.FAINT, screen.SMALL)
  screen.rect(ox + ax * cell, oy + ay * cell, cell - 1, cell - 1, screen.rgb(239, 68, 68))
  for _, t in ipairs(tail) do screen.rect(ox + t[1] * cell, oy + t[2] * cell, cell - 1, cell - 1, screen.MUTED) end
  screen.rect(ox + sx * cell, oy + sy * cell, cell - 1, cell - 1, screen.ACCENT)
  if dead then
    screen.rrect(30, 54, 180, 32, 8, screen.SURFACE)
    screen.textc(120, 64, "Game over  -  Enter", screen.TEXT, screen.BODY)
  end
end
