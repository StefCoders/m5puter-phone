-- Tap Enter to launch a firework.
-- author: m5puter
local parts, rockets
function on_open() parts, rockets = {}, {} end
local function launch() rockets[#rockets + 1] = { x = math.random(40, screen.W - 40), y = screen.H, vy = -(3 + math.random() * 2), tgt = 30 + math.random(40) } end
function on_key(k)
  if k == "enter" or k == " " then launch(); return true end
  if k == "back" then m5.exit(); return true end
  return false
end
function on_tick()
  m5.animate(true)
  if math.random() < 0.04 then launch() end
  for i = #rockets, 1, -1 do
    local r = rockets[i]; r.y = r.y + r.vy
    if r.y <= r.tgt then
      for j = 1, 26 do local a = j / 26 * 6.283; parts[#parts + 1] = { x = r.x, y = r.y, vx = math.cos(a) * (1 + math.random()), vy = math.sin(a) * (1 + math.random()), life = 30, c = math.random(0, 5) } end
      table.remove(rockets, i)
    end
  end
  for i = #parts, 1, -1 do local p = parts[i]; p.x = p.x + p.vx; p.y = p.y + p.vy; p.vy = p.vy + 0.07; p.life = p.life - 1; if p.life <= 0 then table.remove(parts, i) end end
end
function draw()
  screen.fill(screen.BG)
  local cs = { screen.ACCENT, screen.ACCENT2, screen.GOOD, screen.BAD, screen.rgb(255,200,0), screen.rgb(0,220,255) }
  for i = 1, #rockets do screen.circle(rockets[i].x, rockets[i].y, 2, screen.rgb(255, 240, 180)) end
  for i = 1, #parts do local p = parts[i]; screen.circle(p.x, p.y, p.life > 8 and 2 or 1, screen.mix(cs[p.c + 1], screen.BG, math.floor((1 - p.life / 30) * 70))) end
  screen.textc(screen.W / 2, screen.H - 14, "Enter to launch", screen.FAINT, screen.SMALL)
end
