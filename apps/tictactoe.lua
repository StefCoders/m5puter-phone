-- Tic-tac-toe vs the device. Arrows move, Enter places.
-- author: m5puter
local b, cur
local function reset() b = { 0, 0, 0, 0, 0, 0, 0, 0, 0 }; cur = 1 end
local L = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 }, { 1, 4, 7 }, { 2, 5, 8 }, { 3, 6, 9 }, { 1, 5, 9 }, { 3, 5, 7 } }
local function winner()
  for _, l in ipairs(L) do if b[l[1]] ~= 0 and b[l[1]] == b[l[2]] and b[l[2]] == b[l[3]] then return b[l[1]] end end
  for i = 1, 9 do if b[i] == 0 then return 0 end end
  return 3
end
local function find(p)
  for _, l in ipairs(L) do
    local c, empty = 0, 0
    for _, i in ipairs(l) do if b[i] == p then c = c + 1 elseif b[i] == 0 then empty = i end end
    if c == 2 and empty ~= 0 then return empty end
  end
  return 0
end
local function cpu()
  local m = find(2); if m == 0 then m = find(1) end
  if m == 0 and b[5] == 0 then m = 5 end
  if m == 0 then local f = {}; for i = 1, 9 do if b[i] == 0 then f[#f + 1] = i end end; if #f > 0 then m = f[math.random(#f)] end end
  if m ~= 0 then b[m] = 2 end
end
function on_open() reset() end
function on_key(k)
  if winner() ~= 0 then if k == "enter" then reset() elseif k == "back" then m5.exit() end; return true end
  if k == "left" then cur = ((cur - 2) % 9) + 1; return true end
  if k == "right" then cur = (cur % 9) + 1; return true end
  if k == "up" then cur = ((cur - 4) % 9) + 1; return true end
  if k == "down" then cur = ((cur + 2) % 9) + 1; return true end
  if k == "enter" then if b[cur] == 0 then b[cur] = 1; if winner() == 0 then cpu() end end; return true end
  if k == "back" then m5.exit(); return true end
  return false
end
function draw()
  screen.fill(screen.BG)
  local sz = 34; local ox = (screen.W - 3 * sz) / 2; local oy = screen.TOP + 2
  for i = 0, 8 do
    local r = math.floor(i / 3); local c = i % 3
    local x = ox + c * sz; local y = oy + r * sz
    screen.rrect(x + 1, y + 1, sz - 2, sz - 2, 4, (i + 1) == cur and screen.RAISED or screen.SURFACE)
    if b[i + 1] == 1 then screen.textc(x + sz / 2, y + sz / 2 - 9, "X", screen.ACCENT, screen.BOLD)
    elseif b[i + 1] == 2 then screen.textc(x + sz / 2, y + sz / 2 - 9, "O", screen.BAD, screen.BOLD) end
  end
  local w = winner()
  if w == 1 then screen.textc(screen.W / 2, screen.H - 11, "You win - Enter", screen.GOOD, screen.SMALL)
  elseif w == 2 then screen.textc(screen.W / 2, screen.H - 11, "CPU wins - Enter", screen.BAD, screen.SMALL)
  elseif w == 3 then screen.textc(screen.W / 2, screen.H - 11, "Draw - Enter", screen.MUTED, screen.SMALL) end
end
