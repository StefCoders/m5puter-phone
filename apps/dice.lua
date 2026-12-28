-- Roll one to five dice. Press Enter to roll, number keys to pick how many.
-- author: m5puter
local n, vals = 2, {3, 4}
local function roll() for i = 1, n do vals[i] = math.random(1, 6) end end
function on_open() roll() end
function on_key(k)
  if k == "enter" or k == " " then roll(); return true end
  if k >= "1" and k <= "5" then n = tonumber(k); vals = {}; roll(); return true end
  if k == "back" then m5.exit(); return true end
  return false
end
local pips = {
  {{1,1}}, {{0,0},{2,2}}, {{0,0},{1,1},{2,2}},
  {{0,0},{0,2},{2,0},{2,2}}, {{0,0},{0,2},{1,1},{2,0},{2,2}},
  {{0,0},{0,2},{1,0},{1,2},{2,0},{2,2}},
}
function draw()
  screen.fill(screen.BG)
  local size, gap = 44, 10
  local total = n * size + (n - 1) * gap
  local x0 = math.floor((screen.W - total) / 2)
  for i = 1, n do
    local x = x0 + (i - 1) * (size + gap)
    screen.rrect(x, 46, size, size, 10, screen.SURFACE)
    for _, p in ipairs(pips[vals[i]]) do
      screen.circle(x + 11 + p[2] * 11, 57 + p[1] * 11, 4, screen.ACCENT)
    end
  end
  screen.textc(120, 108, "Enter to roll  -  1-5 dice", screen.FAINT, screen.SMALL)
end
