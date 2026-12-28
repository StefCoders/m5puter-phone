-- 2048. Arrow keys slide the tiles, Enter restarts.
-- author: m5puter
local g, score
local function spawn()
  local free = {}
  for i = 1, 16 do if g[i] == 0 then free[#free + 1] = i end end
  if #free > 0 then g[free[math.random(#free)]] = math.random() < 0.9 and 2 or 4 end
end
local function reset() g = {}; for i = 1, 16 do g[i] = 0 end; score = 0; spawn(); spawn() end
local function slide(line)
  local r = {}
  for i = 1, 4 do if line[i] ~= 0 then r[#r + 1] = line[i] end end
  local o = { 0, 0, 0, 0 }; local j = 1; local i = 1
  while i <= #r do
    if r[i + 1] == r[i] then o[j] = r[i] * 2; score = score + o[j]; i = i + 2 else o[j] = r[i]; i = i + 1 end
    j = j + 1
  end
  return o
end
local function move(dir)
  local moved = false
  local function get(r, c) return g[(r - 1) * 4 + c] end
  local function set(r, c, v) g[(r - 1) * 4 + c] = v end
  for k = 1, 4 do
    local line = {}
    for i = 1, 4 do
      if dir == "left" then line[i] = get(k, i)
      elseif dir == "right" then line[i] = get(k, 5 - i)
      elseif dir == "up" then line[i] = get(i, k)
      else line[i] = get(5 - i, k) end
    end
    local o = slide(line)
    for i = 1, 4 do
      local r, c
      if dir == "left" then r, c = k, i
      elseif dir == "right" then r, c = k, 5 - i
      elseif dir == "up" then r, c = i, k
      else r, c = 5 - i, k end
      if get(r, c) ~= o[i] then moved = true end
      set(r, c, o[i])
    end
  end
  if moved then spawn() end
end
function on_open() reset() end
function on_key(k)
  if k == "left" or k == "right" or k == "up" or k == "down" then move(k); return true end
  if k == "enter" then reset(); return true end
  if k == "back" then m5.exit(); return true end
  return false
end
local function col(v)
  local t = { [0] = screen.SURFACE, [2] = screen.rgb(60, 70, 100), [4] = screen.rgb(70, 95, 150), [8] = screen.rgb(230, 160, 60), [16] = screen.rgb(235, 130, 50), [32] = screen.rgb(240, 100, 80), [64] = screen.rgb(240, 70, 60), [128] = screen.rgb(240, 200, 80), [256] = screen.rgb(235, 195, 60), [512] = screen.ACCENT, [1024] = screen.ACCENT2, [2048] = screen.GOOD }
  return t[v] or screen.GOOD
end
function draw()
  screen.fill(screen.BG)
  local sz = 24; local ox = (screen.W - 4 * sz - 9) / 2; local oy = screen.TOP + 1
  for r = 0, 3 do for c = 0, 3 do
    local v = g[r * 4 + c + 1]
    local x = ox + c * (sz + 3); local y = oy + r * (sz + 3)
    screen.rrect(x, y, sz, sz, 4, col(v))
    if v > 0 then screen.textc(x + sz / 2, y + sz / 2 - 6, tostring(v), v <= 4 and screen.TEXT or screen.BG, screen.SMALL) end
  end end
  screen.text(6, screen.H - 12, "Score " .. score, screen.MUTED, screen.SMALL)
end
