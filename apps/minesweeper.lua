-- Minesweeper. Arrows move, Enter digs, F flags. First dig is always safe.
-- author: m5puter
local cols, rows, cell, mines = 12, 8, 14, 14
local ox, oy
local grid, shown, flag, cx, cy, dead, won, started

local function idx(x, y) return y * cols + x + 1 end

local function border(x, y, w, h, c)
  screen.rect(x, y, w, 1, c); screen.rect(x, y + h - 1, w, 1, c)
  screen.rect(x, y, 1, h, c); screen.rect(x + w - 1, y, 1, h, c)
end

local function reset()
  ox = (screen.W - cols * cell) // 2
  oy = screen.TOP + 12
  grid, shown, flag = {}, {}, {}
  for i = 1, cols * rows do grid[i] = 0; shown[i] = false; flag[i] = false end
  cx, cy, dead, won, started = 0, 0, false, false, false
end

local function place(fx, fy)
  local placed = 0
  while placed < mines do
    local x, y = math.random(0, cols - 1), math.random(0, rows - 1)
    if grid[idx(x, y)] ~= -1 and not (x == fx and y == fy) then grid[idx(x, y)] = -1; placed = placed + 1 end
  end
  for y = 0, rows - 1 do for x = 0, cols - 1 do
    if grid[idx(x, y)] ~= -1 then
      local n = 0
      for dy = -1, 1 do for dx = -1, 1 do
        local nx, ny = x + dx, y + dy
        if nx >= 0 and ny >= 0 and nx < cols and ny < rows and grid[idx(nx, ny)] == -1 then n = n + 1 end
      end end
      grid[idx(x, y)] = n
    end
  end end
  started = true
end

local function reveal(x, y)
  if x < 0 or y < 0 or x >= cols or y >= rows then return end
  local i = idx(x, y)
  if shown[i] or flag[i] then return end
  shown[i] = true
  if grid[i] == -1 then dead = true; return end
  if grid[i] == 0 then for dy = -1, 1 do for dx = -1, 1 do reveal(x + dx, y + dy) end end end
end

local function checkWin()
  for i = 1, cols * rows do if grid[i] ~= -1 and not shown[i] then return end end
  won = true
end

function on_open() math.randomseed(m5.millis()); reset() end

function on_key(k)
  if k == "back" then m5.exit(); return true end
  if dead or won then if k == "enter" then reset() end; return true end
  if k == "up" then cy = math.max(0, cy - 1); return true end
  if k == "down" then cy = math.min(rows - 1, cy + 1); return true end
  if k == "left" then cx = math.max(0, cx - 1); return true end
  if k == "right" then cx = math.min(cols - 1, cx + 1); return true end
  if k == "f" or k == "F" then local i = idx(cx, cy); if not shown[i] then flag[i] = not flag[i] end; return true end
  if k == "enter" then
    if not started then place(cx, cy) end
    reveal(cx, cy)
    if not dead then checkWin() end
    return true
  end
  return true
end

function draw()
  screen.fill(screen.BG)
  local mc = 0
  for i = 1, cols * rows do if flag[i] then mc = mc + 1 end end
  screen.text(6, screen.TOP + 1, "Mines " .. (mines - mc), screen.FAINT, screen.SMALL)
  for y = 0, rows - 1 do for x = 0, cols - 1 do
    local i = idx(x, y)
    local px, py = ox + x * cell, oy + y * cell
    if shown[i] then
      screen.rect(px, py, cell - 1, cell - 1, screen.SURFACE)
      if grid[i] == -1 then screen.circle(px + cell // 2, py + cell // 2, 3, screen.BAD)
      elseif grid[i] > 0 then screen.text(px + 4, py + 1, tostring(grid[i]), screen.TEXT, screen.SMALL) end
    else
      screen.rect(px, py, cell - 1, cell - 1, screen.RAISED)
      if flag[i] then screen.rect(px + 4, py + 3, cell - 8, cell - 6, screen.ACCENT) end
    end
  end end
  border(ox + cx * cell, oy + cy * cell, cell, cell, screen.ACCENT)
  if dead then screen.textc(screen.W // 2, screen.H - 11, "Boom!  Enter to retry", screen.BAD, screen.SMALL)
  elseif won then screen.textc(screen.W // 2, screen.H - 11, "Cleared!  Enter for new", screen.GOOD, screen.SMALL)
  else screen.text(6, screen.H - 11, "Move  \xC2\xB7  Enter dig  \xC2\xB7  F flag", screen.FAINT, screen.SMALL) end
end
