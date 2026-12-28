-- Memory. Arrows move, Enter flips. Match every pair.
-- author: m5puter
local cards, shown, matched, cur, first, lockt
local syms = { "A", "B", "C", "D", "E", "F", "G", "H" }
local function reset()
  local d = {}
  for i = 1, 8 do d[#d + 1] = i; d[#d + 1] = i end
  for i = #d, 2, -1 do local j = math.random(i); d[i], d[j] = d[j], d[i] end
  cards = d; shown = {}; matched = {}
  for i = 1, 16 do shown[i] = false; matched[i] = false end
  cur = 1; first = 0; lockt = 0
end
function on_open() reset() end
function on_key(k)
  if lockt > 0 then return true end
  if k == "left" then cur = ((cur - 2) % 16) + 1; return true end
  if k == "right" then cur = (cur % 16) + 1; return true end
  if k == "up" then cur = ((cur - 5) % 16) + 1; return true end
  if k == "down" then cur = ((cur + 3) % 16) + 1; return true end
  if k == "enter" then
    if not shown[cur] and not matched[cur] then
      shown[cur] = true
      if first == 0 then first = cur
      elseif cards[first] == cards[cur] then matched[first] = true; matched[cur] = true; first = 0
      else lockt = m5.millis() + 700 end
    end
    return true
  end
  if k == "back" then m5.exit(); return true end
  return false
end
function on_tick()
  m5.animate(true)
  if lockt > 0 and m5.millis() >= lockt then
    for i = 1, 16 do if not matched[i] then shown[i] = false end end
    first = 0; lockt = 0
  end
end
function draw()
  screen.fill(screen.BG)
  local sz = 24; local ox = (screen.W - 4 * sz - 9) / 2; local oy = screen.TOP + 1
  for i = 0, 15 do
    local r = math.floor(i / 4); local c = i % 4
    local x = ox + c * (sz + 3); local y = oy + r * (sz + 3)
    local face = shown[i + 1] or matched[i + 1]
    local bg = matched[i + 1] and screen.GOOD or ((i + 1) == cur and screen.RAISED or screen.SURFACE)
    screen.rrect(x, y, sz, sz, 4, bg)
    if face then screen.textc(x + sz / 2, y + sz / 2 - 6, syms[cards[i + 1]], matched[i + 1] and screen.BG or screen.TEXT, screen.SMALL) end
  end
end
