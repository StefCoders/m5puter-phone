-- Conway's Game of Life. Enter reseeds, Space pauses.
-- author: m5puter
local cell = 6
local cw, ch, grid, nxt, run, last
local function seed()
  cw = math.floor(screen.W / cell)
  ch = math.floor((screen.H - screen.TOP) / cell)
  grid, nxt = {}, {}
  for i = 1, cw * ch do grid[i] = math.random() < 0.3 and 1 or 0 end
  run, last = true, 0
end
local function at(x, y) if x < 0 or y < 0 or x >= cw or y >= ch then return 0 end return grid[y * cw + x + 1] end
function on_open() seed() end
function on_key(k)
  if k == "enter" then seed(); return true end
  if k == " " then run = not run; return true end
  if k == "back" then m5.exit(); return true end
  return false
end
function on_tick()
  m5.animate(true)
  local now = m5.millis()
  if not run or now - last < 110 then return end
  last = now
  for y = 0, ch - 1 do for x = 0, cw - 1 do
    local n = at(x-1,y-1)+at(x,y-1)+at(x+1,y-1)+at(x-1,y)+at(x+1,y)+at(x-1,y+1)+at(x,y+1)+at(x+1,y+1)
    local i = y * cw + x + 1
    nxt[i] = (grid[i] == 1 and (n == 2 or n == 3)) or (grid[i] == 0 and n == 3)
    nxt[i] = nxt[i] and 1 or 0
  end end
  grid, nxt = nxt, grid
end
function draw()
  screen.fill(screen.BG)
  for y = 0, ch - 1 do for x = 0, cw - 1 do
    if grid[y * cw + x + 1] == 1 then screen.rect(x * cell, screen.TOP + y * cell, cell - 1, cell - 1, screen.ACCENT) end
  end end
end
