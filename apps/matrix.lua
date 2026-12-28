-- Matrix digital rain.
-- author: m5puter
local cols, drops
local chars = "01<>[]{}/*-+=#@$%&ABCDEFxyz"
local function init()
  cols = math.floor(screen.W / 8)
  drops = {}
  for i = 1, cols do drops[i] = math.random(-screen.H, 0) end
end
function on_open() init() end
function on_key(k) if k == "back" then m5.exit(); return true end return false end
function on_tick()
  m5.animate(true)
  for i = 1, cols do
    drops[i] = drops[i] + 7
    if drops[i] - 100 > screen.H then drops[i] = math.random(-40, 0) end
  end
end
function draw()
  screen.fill(screen.BG)
  local g = math.floor(m5.millis() / 70)
  for i = 1, cols do
    local x = (i - 1) * 8
    for j = 0, 7 do
      local yy = drops[i] - j * 14
      if yy > 0 and yy < screen.H then
        local ci = (g + i * 3 + j) % #chars + 1
        local c = j == 0 and screen.rgb(210, 255, 210) or screen.mix(screen.rgb(0, 230, 70), screen.BG, math.min(92, j * 15))
        screen.text(x, yy, chars:sub(ci, ci), c, screen.SMALL)
      end
    end
  end
end
