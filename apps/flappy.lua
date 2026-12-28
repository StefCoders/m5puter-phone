-- Flap! Space or Up to fly through the gaps.
-- author: m5puter
local y, vy, pipes, score, dead
local GAP = 48
local function reset()
  y = screen.H / 2; vy = 0; pipes = {}; score = 0; dead = false
  for i = 1, 3 do pipes[i] = { x = screen.W + i * 80, gap = math.random(screen.TOP + 22, screen.H - 32) } end
end
function on_open() reset() end
function on_key(k)
  if k == " " or k == "up" or k == "enter" then if dead then reset() else vy = -3.4 end; return true end
  if k == "back" then m5.exit(); return true end
  return false
end
function on_tick()
  m5.animate(true)
  if dead then return end
  vy = vy + 0.22; y = y + vy
  if y < screen.TOP or y > screen.H then dead = true end
  for i = 1, #pipes do
    local p = pipes[i]; p.x = p.x - 2
    if p.x < -16 then p.x = p.x + 240; p.gap = math.random(screen.TOP + 22, screen.H - 32); score = score + 1 end
    if p.x < 34 and p.x > 10 and (y < p.gap - GAP / 2 or y > p.gap + GAP / 2) then dead = true end
  end
end
function draw()
  screen.fill(screen.BG)
  for i = 1, #pipes do
    local p = pipes[i]
    screen.rect(p.x, screen.TOP, 16, p.gap - GAP / 2 - screen.TOP, screen.GOOD)
    screen.rect(p.x, p.gap + GAP / 2, 16, screen.H - (p.gap + GAP / 2), screen.GOOD)
  end
  screen.circle(28, y, 5, dead and screen.BAD or screen.rgb(255, 200, 0))
  screen.textc(screen.W / 2, screen.TOP + 2, tostring(score), screen.MUTED, screen.BODY)
  if dead then screen.textc(screen.W / 2, screen.H / 2, "Tap to retry", screen.TEXT, screen.BODY) end
end
