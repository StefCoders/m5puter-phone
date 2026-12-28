-- Catch the falling drops. Left/Right to move the basket.
-- author: m5puter
local px, drops, score, miss
local pw = 36
function on_open() px = (screen.W - pw) / 2; drops = {}; score = 0; miss = 0 end
function on_key(k)
  if k == "left" then px = px - 18; return true end
  if k == "right" then px = px + 18; return true end
  if k == "back" then m5.exit(); return true end
  return false
end
function on_tick()
  m5.animate(true)
  px = math.max(0, math.min(screen.W - pw, px))
  if math.random() < 0.05 then drops[#drops + 1] = { x = math.random(6, screen.W - 6), y = screen.TOP, c = math.random(0, 2) } end
  for i = #drops, 1, -1 do
    local d = drops[i]; d.y = d.y + 3
    if d.y > screen.H - 8 then
      if d.x > px and d.x < px + pw then score = score + 1 else miss = miss + 1 end
      table.remove(drops, i)
    end
  end
end
function draw()
  screen.fill(screen.BG)
  local cs = { screen.ACCENT, screen.GOOD, screen.rgb(255, 180, 0) }
  for i = 1, #drops do screen.circle(drops[i].x, drops[i].y, 3, cs[drops[i].c + 1]) end
  screen.rrect(px, screen.H - 6, pw, 4, 2, screen.TEXT)
  screen.text(6, screen.TOP + 2, "Caught " .. score, screen.MUTED, screen.SMALL)
  local m = "Missed " .. miss
  screen.text(screen.W - 6 - screen.width(m, screen.SMALL), screen.TOP + 2, m, screen.FAINT, screen.SMALL)
end
