-- Random number generator. Type a max, Enter rolls 1..max. Up/Down nudge the max.
-- author: m5puter
local maxn, last, hist, input = 100, nil, {}, ""

local function roll()
  if maxn < 1 then maxn = 1 end
  last = math.random(1, maxn)
  table.insert(hist, 1, last)
  if #hist > 8 then table.remove(hist) end
end

function on_open()
  math.randomseed(m5.millis() + m5.epoch())
  maxn, last, hist, input = 100, nil, {}, ""
end

function on_key(k)
  if k == "back" then
    if input ~= "" then input = input:sub(1, -2) else m5.exit() end
    return true
  end
  if k == "enter" then
    if input ~= "" then maxn = math.max(1, math.tointeger(tonumber(input)) or 100); input = "" end
    roll(); return true
  end
  if k == "up" then maxn = maxn + 1; return true end
  if k == "down" then maxn = math.max(1, maxn - 1); return true end
  if k:match("^[0-9]$") then input = input .. k; return true end
  return true
end

function draw()
  screen.fill(screen.BG)
  screen.text(10, screen.TOP + 6, "Random  1.." .. (input ~= "" and input or tostring(maxn)), screen.FAINT, screen.SMALL)
  if last then
    local s = tostring(last)
    screen.text((screen.W - screen.width(s, screen.HUGE)) // 2, screen.TOP + 26, s, screen.ACCENT, screen.HUGE)
  else
    screen.textc(screen.W // 2, screen.TOP + 40, "Enter to roll", screen.MUTED, screen.BODY)
  end
  local hx = ""
  for i, v in ipairs(hist) do if i > 1 then hx = hx .. ", " end; hx = hx .. v end
  screen.text(10, screen.H - 26, hx, screen.FAINT, screen.SMALL)
  screen.text(10, screen.H - 12, "Enter roll  \xC2\xB7  type max  \xC2\xB7  Del back", screen.FAINT, screen.SMALL)
end
