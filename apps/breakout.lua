-- Breakout. Left/Right move, Enter launches.
-- author: m5puter
local pw = 36
local px, bx, by, vx, vy, bricks, cols, rows, bw, live
local function newball() bx = px + pw / 2; by = screen.H - 16; vx = 2; vy = -2.4; live = false end
local function setup()
  cols = 8; rows = 4; bw = math.floor(screen.W / cols)
  bricks = {}; for i = 1, cols * rows do bricks[i] = 1 end
  px = (screen.W - pw) / 2; newball()
end
function on_open() setup() end
function on_key(k)
  if k == "left" then px = px - 18; return true end
  if k == "right" then px = px + 18; return true end
  if k == "enter" or k == " " then live = true; return true end
  if k == "back" then m5.exit(); return true end
  return false
end
function on_tick()
  m5.animate(true)
  px = math.max(0, math.min(screen.W - pw, px))
  if not live then bx = px + pw / 2; return end
  bx = bx + vx; by = by + vy
  if bx < 3 or bx > screen.W - 3 then vx = -vx end
  if by < screen.TOP + 3 then vy = -vy end
  if by > screen.H - 10 and by < screen.H - 4 and bx > px and bx < px + pw then vy = -math.abs(vy); vx = vx + (bx - (px + pw / 2)) * 0.05 end
  if by > screen.H then newball() end
  local top = screen.TOP + 4
  local cx = math.floor(bx / bw)
  local cy = math.floor((by - top) / 10)
  if cy >= 0 and cy < rows and cx >= 0 and cx < cols then
    local i = cy * cols + cx + 1
    if bricks[i] == 1 then bricks[i] = 0; vy = -vy end
  end
end
function draw()
  screen.fill(screen.BG)
  local top = screen.TOP + 4
  local cs = { screen.ACCENT, screen.ACCENT2, screen.GOOD, screen.rgb(255, 180, 0) }
  for y = 0, rows - 1 do for x = 0, cols - 1 do
    if bricks[y * cols + x + 1] == 1 then screen.rrect(x * bw + 1, top + y * 10, bw - 2, 8, 2, cs[(y % 4) + 1]) end
  end end
  screen.rrect(px, screen.H - 8, pw, 4, 2, screen.TEXT)
  screen.circle(bx, by, 3, screen.TEXT)
  if not live then screen.textc(screen.W / 2, screen.H / 2, "Enter to launch", screen.FAINT, screen.SMALL) end
end
