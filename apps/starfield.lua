-- Warp-speed starfield.
-- author: m5puter
local stars = {}
local function reset(s) s.x = (math.random() - 0.5) * screen.W; s.y = (math.random() - 0.5) * screen.H; s.z = math.random() * screen.W end
function on_open() for i = 1, 90 do stars[i] = {}; reset(stars[i]) end end
function on_key(k) if k == "back" then m5.exit(); return true end return false end
function on_tick() m5.animate(true); for i = 1, #stars do stars[i].z = stars[i].z - 6; if stars[i].z < 1 then reset(stars[i]); stars[i].z = screen.W end end end
function draw()
  screen.fill(screen.BG)
  local cx, cy = screen.W / 2, screen.H / 2
  for i = 1, #stars do
    local s = stars[i]
    local k = 128 / s.z
    local x = cx + s.x * k
    local y = cy + s.y * k
    if x > 0 and x < screen.W and y > 0 and y < screen.H then
      local r = (1 - s.z / screen.W) * 2.5
      local c = screen.mix(screen.TEXT, screen.BG, math.floor(s.z / screen.W * 70))
      screen.circle(x, y, r < 1 and 1 or r, c)
    end
  end
end
